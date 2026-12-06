// Linux linker wrappers exercise the real open() transaction without hardware.
#include "../main/nfc/nfc_i2c_device.hpp"
#include <cassert>
#include <cstdarg>
#include <iostream>

namespace {
constexpr int fake_fd = 12345;
uint8_t expected_addr = 0x50;
uint8_t identity = 0x2A;
int transfer_result = 2;
int initial_failures = 0;
bool probing = true;
bool fd_closed = false;
int transfers = 0;
int raw_reads = 0;
int raw_writes = 0;
}

extern "C" {
int __real_open(const char *, int, ...);
int __real_close(int);
int __real_ioctl(int, unsigned long, ...);
ssize_t __real_read(int, void *, size_t);
ssize_t __real_write(int, const void *, size_t);

int __wrap_open(const char *path, int flags, ...) {
    if (std::string(path) == "/dev/i2c-test") return fake_fd;
    mode_t mode = 0;
    if (flags & O_CREAT) {
        va_list args; va_start(args, flags); mode = va_arg(args, int); va_end(args);
    }
    return __real_open(path, flags, mode);
}
int __wrap_close(int fd) {
    if (fd != fake_fd) return __real_close(fd);
    fd_closed = true;
    return 0;
}
int __wrap_ioctl(int fd, unsigned long request, ...) {
    va_list args; va_start(args, request);
    if (request == I2C_SLAVE && fd == fake_fd) {
        assert(va_arg(args, long) == expected_addr);
        va_end(args); return 0;
    }
    void *arg = va_arg(args, void *); va_end(args);
    if (fd != fake_fd) return __real_ioctl(fd, request, arg);
    assert(request == I2C_RDWR);
    auto *data = static_cast<i2c_rdwr_ioctl_data *>(arg);
    if (!probing) return 2;
    ++transfers;
    assert(data->nmsgs == 2);
    auto *msg = data->msgs;
    assert(msg[0].addr == expected_addr && msg[1].addr == expected_addr);
    assert(msg[0].flags == 0 && msg[1].flags == I2C_M_RD);
    if (expected_addr == 0x50) {
        assert(msg[0].len == 1 && msg[0].buf[0] == 0x7F);
        assert(msg[1].len == 1);
        msg[1].buf[0] = identity;
    } else {
        assert(msg[0].len == 2 && msg[0].buf[0] == 0 && msg[0].buf[1] == 2);
        assert(msg[1].len == 2);
        msg[1].buf[0] = 0; msg[1].buf[1] = 0; // zero firmware is a valid read
    }
    if (transfers <= initial_failures) {
        errno = EREMOTEIO;
        return -1;
    }
    if (transfer_result < 0) errno = EREMOTEIO;
    return transfer_result;
}
ssize_t __wrap_read(int fd, void *buf, size_t len) {
    if (fd != fake_fd) return __real_read(fd, buf, len);
    ++raw_reads; return -1;
}
ssize_t __wrap_write(int fd, const void *buf, size_t len) {
    if (fd != fake_fd) return __real_write(fd, buf, len);
    if (probing) ++raw_writes;
    return static_cast<ssize_t>(len);
}
}

static void check(uint8_t addr, uint8_t ic, int result, bool expected, int boot_nacks = 0) {
    expected_addr = addr; identity = ic; transfer_result = result;
    initial_failures = boot_nacks;
    probing = true; fd_closed = false; transfers = raw_reads = raw_writes = 0;
    nfc_app::I2cGroveNfcDevice device;
    std::string error = "stale error";
    errno = EIO; // successful zero-valued reads must not depend on stale errno
    assert(device.open("/dev/i2c-test", addr, &error) == expected);
    assert(device.is_open() == expected);
    assert(error.empty() == expected);
    assert(fd_closed == !expected);
    const int expected_transfers = addr == 0x48 ? (expected ? boot_nacks + 1 : 11) : 1;
    assert(transfers == expected_transfers && raw_reads == 0 && raw_writes == 0);
    probing = false;
    device.close();
    assert(fd_closed);
}

int main() {
    check(0x50, 0x2A, 2, true);   // ST25R3916 U216
    check(0x50, 0x31, 2, true);   // ST25R3916B
    check(0x50, 0x00, 2, false);
    check(0x50, 0xFF, 2, false);
    check(0x50, 0x2A, -1, false);
    check(0x50, 0x2A, 1, false);  // partial I2C transaction
    check(0x48, 0, 2, true);
    check(0x48, 0, 2, true, 2);  // MCU NACKs during firmware startup
    check(0x48, 0, -1, false);
    check(0x48, 0, 1, false);
    std::cout << "PASS: protocol-specific read-only I2C open, identity validation, stale errno, boot NACK recovery and bounded transfer failures\n";
}
