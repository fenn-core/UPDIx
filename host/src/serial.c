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


int serial_open(const char *path, unsigned int baudrate)
{
    struct termios termios_instance;
    int original_errno;
    speed_t speed_baudrate = get_baudrate(baudrate);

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
