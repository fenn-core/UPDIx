#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define UPDIX_HOST_SERIAL_TIMEOUT 1000UL


static speed_t get_baudrate(unsigned int baudrate)
{
    switch (baudrate)
    {
    case 9600:
        return B9600;
    case 19200:
        return B19200;
    case 38400:
        return B38400;
    case 57600:
        return B57600;
    case 115200:
        return B115200;
    case 230400:
        return B230400;
    case 460800:
        return B460800;
    case 500000:
        return B500000;
    case 576000:
        return B576000;
    case 921600:
        return B921600;
    case 1000000:
        return B1000000;
    case 1152000:
        return B1152000;
    case 1500000:
        return B1500000;
    case 2000000:
        return B2000000;
    case 2500000:
        return B2500000;
    case 3000000:
        return B3000000;
    case 3500000:
        return B3500000;
    case 4000000:
        return B4000000;
    default:
        return (speed_t)-1;
    }
}


static int serial_wait(int fd, short events, uint64_t deadline)
{
    /*
     * Shared static helper for serial
     * continue on 0, propagate the error on -1
     */

    struct timespec ts;
    struct pollfd pfd = {.fd = fd, .events = events};

    if (clock_gettime(CLOCK_MONOTONIC, &ts))
    {
        return -1;
    }

    uint64_t current_time = ts.tv_sec * 1000UL + ts.tv_nsec / 1000000UL;

    if (current_time >= deadline)
    {
        errno = ETIMEDOUT;
        return -1;
    }

    pfd.revents = 0;
    int status = poll(&pfd, 1, deadline - current_time);

    if (status > 0)
    {
        if (pfd.revents & POLLERR)
        {
            errno = EIO;
            goto exception;
        }

        if (pfd.revents & POLLHUP)
        {
            errno = EIO;
            goto exception;
        }

        if (pfd.revents & POLLNVAL)
        {
            errno = EBADF;
            goto exception;
        }

        if (pfd.revents & events)
        {
            return 0;
        }

        errno = EIO;
    exception:
        return -1;
    }

    if (status == 0)
    {
        errno = ETIMEDOUT;
        return -1;
    }

    if (status == -1 && errno == EINTR)
    {
        return 0;
    }

    if (status == -1)
    {
        return -1;
    }
}


int serial_open(const char *path, unsigned int baudrate)
{
    struct termios termios_instance;
    int original_errno;
    speed_t speed_baudrate = get_baudrate(baudrate);

    termios_instance.c_cc[VMIN]  = 0;
    termios_instance.c_cc[VTIME] = 0;

    if (speed_baudrate == -1)
    {
        return -1;
    }

    const int fd = open(path, O_RDWR | O_NOCTTY | O_NONBLOCK);

    if (fd == -1)
    {
        return -1;
    }

    if (tcgetattr(fd, &termios_instance) == -1)
    {
        goto error_with_close;
    }

    cfmakeraw(&termios_instance);

    if (cfsetispeed(&termios_instance, speed_baudrate) == -1)
    {
        goto error_with_close;
    }

    if (cfsetospeed(&termios_instance, speed_baudrate))
    {
        goto error_with_close;
    }

    termios_instance.c_cflag &= ~(PARENB | CSTOPB | CRTSCTS | CSIZE);
    termios_instance.c_cflag |= (CREAD | CLOCAL | CS8);

    if (tcsetattr(fd, TCSANOW, &termios_instance) == -1)
    {
        goto error_with_close;
    }

    return fd;

error_with_close:
    original_errno = errno;
    close(fd);
    errno = original_errno;
    return -1;
}


int serial_write_all(int fd, const uint8_t *buffer, size_t n)
{
    struct timespec ts;
    size_t offset = 0;

    if (clock_gettime(CLOCK_MONOTONIC, &ts))
    {
        return -1;
    }

    uint64_t deadline =
        ts.tv_sec * 1000UL + ts.tv_nsec / 1000000UL + UPDIX_HOST_SERIAL_TIMEOUT;

    while (offset < n)
    {
        if (clock_gettime(CLOCK_MONOTONIC, &ts))
        {
            return -1;
        }

        uint64_t current_time = ts.tv_sec * 1000UL + ts.tv_nsec / 1000000UL;

        if (current_time >= deadline)
        {
            errno = ETIMEDOUT;
            return -1;
        }

        ssize_t written_bytes = write(fd, buffer + offset, n - offset);

        if (written_bytes > 0)
        {
            offset += written_bytes;
        }

        if (written_bytes == 0)
        {
            errno = ETIMEDOUT;
            return -1;
        }

        if (written_bytes == -1 && errno == EINTR)
        {
            continue;
        }

        if (written_bytes == -1 && (errno == EAGAIN || errno == EWOULDBLOCK))
        {
            int status = serial_wait(fd, POLLOUT, deadline);

            if (status == -1)
            {
                return -1;
            }
            if (status == 0)
            {
                continue;
            }
        }

        if (written_bytes == -1)
        {
            return -1;
        }
    }

    return 0;
}


int serial_read_exact(int fd, uint8_t *buffer, size_t n, unsigned int timeout_ms)
{
    struct timespec ts;
    size_t offset = 0;

    if (clock_gettime(CLOCK_MONOTONIC, &ts))
    {
        return -1;
    }

    uint64_t deadline = ts.tv_sec * 1000UL + ts.tv_nsec / 1000000UL + timeout_ms;

    while (offset < n)
    {
        if (clock_gettime(CLOCK_MONOTONIC, &ts))
        {
            return -1;
        }

        uint64_t current_time = ts.tv_sec * 1000UL + ts.tv_nsec / 1000000UL;

        if (current_time >= deadline)
        {
            errno = ETIMEDOUT;
            return -1;
        }

        ssize_t read_bytes = read(fd, buffer + offset, n - offset);

        if (read_bytes > 0)
        {
            offset += read_bytes;
        }

        if (read_bytes == 0)
        {
            int status = serial_wait(fd, POLLIN, deadline);

            if (status == -1)
            {
                return -1;
            }
            if (status == 0)
            {
                continue;
            }
        }

        if (read_bytes == -1 && errno == EINTR)
        {
            continue;
        }

        if (read_bytes == -1 && (errno == EAGAIN || errno == EWOULDBLOCK))
        {
            int status = serial_wait(fd, POLLIN, deadline);

            if (status == -1)
            {
                return -1;
            }
            if (status == 0)
            {
                continue;
            }
        }

        if (read_bytes == -1)
        {
            return -1;
        }
    }

    return 0;
}
