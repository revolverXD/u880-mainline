/*
 * u880-gyro: exposes the Qualcomm ADSP SSC 6-axis IMU (QST qmi8658 gyroscope +
 * accelerometer via libssc) to Linux games and emulators:
 *
 *   1. Default mode: DSU (cemuhook) UDP motion server on 127.0.0.1:26760
 *      (works with Dolphin, Cemu, Ryujinx, Yuzu/Eden, RetroArch, GyroDSU).
 *      On-demand power management: sensors stay CLOSED while no client is
 *      subscribed (0 mW idle) and automatically close 5 s after the last
 *      client request.
 *   2. --evdev mode: standard Linux uinput INPUT_PROP_ACCELEROMETER device
 *      ("U880 6-Axis IMU") with ABS_X/Y/Z (accel) + ABS_RX/RY/RZ (gyro).
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include <linux/uinput.h>

#include <glib.h>
#include <glib-unix.h>
#include <gio/gio.h>
#include <libssc/libssc.h>

#define DSU_PORT          26760
#define DSU_PROTOCOL_VER  1001
#define DSU_MSG_VERSION   0x100000
#define DSU_MSG_PORTS     0x100001
#define DSU_MSG_PADDATA   0x100002
#define RAD_TO_DEG        (180.0f / 3.14159265358979323846f)
#define GRAVITY_MS2       9.80665f
#define CLIENT_TIMEOUT_US (5LL * 1000000LL)

static GMainLoop *g_loop = NULL;
static SSCSensorGyroscope *g_gyro = NULL;
static SSCSensorAccelerometer *g_accel = NULL;
static gboolean g_sensors_open = FALSE;
static gboolean g_evdev_mode = FALSE;
static int g_uinput_fd = -1;
static int g_udp_fd = -1;

/* Latest 6-axis sample */
static float g_ax = 0.0f, g_ay = 0.0f, g_az = 1.0f; /* g */
static float g_gx = 0.0f, g_gy = 0.0f, g_gz = 0.0f; /* deg/s */
static uint32_t g_pkt_counter = 0;

/* Single active DSU client */
static struct sockaddr_in g_client_addr;
static gboolean g_has_client = FALSE;
static gint64 g_client_last_us = 0;

/* Standard IEEE 802.3 CRC32 for DSU packets */
static uint32_t crc32_calc(const uint8_t *data, size_t len)
{
	uint32_t crc = 0xFFFFFFFFu;
	for (size_t i = 0; i < len; i++) {
		crc ^= data[i];
		for (int b = 0; b < 8; b++)
			crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1u));
	}
	return ~crc;
}

static uint64_t monotonic_us(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)(ts.tv_nsec / 1000ULL);
}

static void put_le16(uint8_t *p, uint16_t v)
{
	p[0] = v & 0xFF;
	p[1] = (v >> 8) & 0xFF;
}

static void put_le32(uint8_t *p, uint32_t v)
{
	p[0] = v & 0xFF;
	p[1] = (v >> 8) & 0xFF;
	p[2] = (v >> 16) & 0xFF;
	p[3] = (v >> 24) & 0xFF;
}

static void put_le64(uint8_t *p, uint64_t v)
{
	put_le32(p, (uint32_t)(v & 0xFFFFFFFFu));
	put_le32(p + 4, (uint32_t)(v >> 32));
}

static void put_f32(uint8_t *p, float f)
{
	uint32_t u;
	memcpy(&u, &f, sizeof(u));
	put_le32(p, u);
}

static uint32_t get_le32(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
	       ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void dsu_finalize_and_send(uint8_t *pkt, size_t total_len, const struct sockaddr_in *dst)
{
	/* Header: "DSUS" (4), version (2), payload_len excluding 16-byte header (2), crc32 (4), server_id (4) */
	memcpy(pkt, "DSUS", 4);
	put_le16(pkt + 4, DSU_PROTOCOL_VER);
	put_le16(pkt + 6, (uint16_t)(total_len - 16));
	put_le32(pkt + 8, 0);
	put_le32(pkt + 12, 0x55383830u); /* "U880" */
	uint32_t crc = crc32_calc(pkt, total_len);
	put_le32(pkt + 8, crc);
	sendto(g_udp_fd, pkt, total_len, 0, (const struct sockaddr *)dst, sizeof(*dst));
}

static void dsu_send_pad_data(void)
{
	if (!g_has_client || g_udp_fd < 0)
		return;

	uint8_t pkt[100];
	memset(pkt, 0, sizeof(pkt));
	put_le32(pkt + 16, DSU_MSG_PADDATA);
	pkt[20] = 0; /* slot 0 */
	pkt[21] = 2; /* state: connected */
	pkt[22] = 2; /* model: full gyro */
	pkt[23] = 1; /* connection: USB/internal */
	/* MAC: 00:08:80:00:00:01 */
	pkt[24] = 0x00; pkt[25] = 0x08; pkt[26] = 0x80;
	pkt[27] = 0x00; pkt[28] = 0x00; pkt[29] = 0x01;
	pkt[30] = 0x05; /* battery: full */
	pkt[31] = 1;    /* active */
	put_le32(pkt + 32, g_pkt_counter++);
	/* Motion timestamp (us) at offset 68 */
	put_le64(pkt + 68, monotonic_us());
	/* Accel (g) at offsets 76, 80, 84 */
	put_f32(pkt + 76, g_ax);
	put_f32(pkt + 80, g_ay);
	put_f32(pkt + 84, g_az);
	/* Gyro (deg/s: pitch, yaw, roll) at offsets 88, 92, 96 */
	put_f32(pkt + 88, g_gx);
	put_f32(pkt + 92, g_gy);
	put_f32(pkt + 96, g_gz);

	dsu_finalize_and_send(pkt, sizeof(pkt), &g_client_addr);
}

static int uinput_create_imu(void)
{
	struct uinput_setup usetup;
	struct uinput_abs_setup abs_setup;
	int fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
	if (fd < 0) {
		fprintf(stderr, "u880-gyro: open /dev/uinput failed: %s\n", strerror(errno));
		return -1;
	}

	if (ioctl(fd, UI_SET_PROPBIT, INPUT_PROP_ACCELEROMETER) < 0 ||
	    ioctl(fd, UI_SET_EVBIT, EV_ABS) < 0 ||
	    ioctl(fd, UI_SET_EVBIT, EV_SYN) < 0) {
		close(fd);
		return -1;
	}

	const int accel_axes[3] = { ABS_X, ABS_Y, ABS_Z };
	for (int i = 0; i < 3; i++) {
		ioctl(fd, UI_SET_ABSBIT, accel_axes[i]);
		memset(&abs_setup, 0, sizeof(abs_setup));
		abs_setup.code = accel_axes[i];
		abs_setup.absinfo.minimum = -160000;
		abs_setup.absinfo.maximum =  160000;
		abs_setup.absinfo.resolution = 1000; /* 1000 units = 1 m/s^2 */
		ioctl(fd, UI_ABS_SETUP, &abs_setup);
	}

	const int gyro_axes[3] = { ABS_RX, ABS_RY, ABS_RZ };
	for (int i = 0; i < 3; i++) {
		ioctl(fd, UI_SET_ABSBIT, gyro_axes[i]);
		memset(&abs_setup, 0, sizeof(abs_setup));
		abs_setup.code = gyro_axes[i];
		abs_setup.absinfo.minimum = -2000000;
		abs_setup.absinfo.maximum =  2000000;
		abs_setup.absinfo.resolution = 1000; /* 1000 units = 1 deg/s */
		ioctl(fd, UI_ABS_SETUP, &abs_setup);
	}

	memset(&usetup, 0, sizeof(usetup));
	usetup.id.bustype = BUS_VIRTUAL;
	usetup.id.vendor  = 0x05c6;
	usetup.id.product = 0x0881;
	usetup.id.version = 1;
	snprintf(usetup.name, UINPUT_MAX_NAME_SIZE, "U880 6-Axis IMU");

	if (ioctl(fd, UI_DEV_SETUP, &usetup) < 0 ||
	    ioctl(fd, UI_DEV_CREATE) < 0) {
		close(fd);
		return -1;
	}
	return fd;
}

static void evdev_emit(void)
{
	if (g_uinput_fd < 0)
		return;
	struct input_event ev[7];
	memset(ev, 0, sizeof(ev));
	ev[0].type = EV_ABS; ev[0].code = ABS_X;  ev[0].value = (int32_t)(g_ax * GRAVITY_MS2 * 1000.0f);
	ev[1].type = EV_ABS; ev[1].code = ABS_Y;  ev[1].value = (int32_t)(g_ay * GRAVITY_MS2 * 1000.0f);
	ev[2].type = EV_ABS; ev[2].code = ABS_Z;  ev[2].value = (int32_t)(g_az * GRAVITY_MS2 * 1000.0f);
	ev[3].type = EV_ABS; ev[3].code = ABS_RX; ev[3].value = (int32_t)(g_gx * 1000.0f);
	ev[4].type = EV_ABS; ev[4].code = ABS_RY; ev[4].value = (int32_t)(g_gy * 1000.0f);
	ev[5].type = EV_ABS; ev[5].code = ABS_RZ; ev[5].value = (int32_t)(g_gz * 1000.0f);
	ev[6].type = EV_SYN; ev[6].code = SYN_REPORT; ev[6].value = 0;
	(void)!write(g_uinput_fd, ev, sizeof(ev));
}

static void on_gyro_measurement(SSCSensorGyroscope *s, gfloat x, gfloat y, gfloat z, gpointer ud)
{
	(void)s; (void)ud;
	g_gx = x * RAD_TO_DEG;
	g_gy = y * RAD_TO_DEG;
	g_gz = z * RAD_TO_DEG;
	if (g_evdev_mode)
		evdev_emit();
	else
		dsu_send_pad_data();
}

static void on_accel_measurement(SSCSensorAccelerometer *s, gfloat x, gfloat y, gfloat z, gpointer ud)
{
	(void)s; (void)ud;
	g_ax = x / GRAVITY_MS2;
	g_ay = y / GRAVITY_MS2;
	g_az = z / GRAVITY_MS2;
}

static void sensors_open(void)
{
	GError *err = NULL;
	if (g_sensors_open)
		return;

	if (!g_gyro) {
		g_gyro = ssc_sensor_gyroscope_new_sync(NULL, &err);
		if (!g_gyro) {
			fprintf(stderr, "u880-gyro: gyro new failed: %s\n", err ? err->message : "?");
			g_clear_error(&err);
			return;
		}
		g_signal_connect(g_gyro, "measurement", G_CALLBACK(on_gyro_measurement), NULL);
	}
	if (!g_accel) {
		g_accel = ssc_sensor_accelerometer_new_sync(NULL, &err);
		if (!g_accel) {
			fprintf(stderr, "u880-gyro: accel new failed: %s\n", err ? err->message : "?");
			g_clear_error(&err);
		} else {
			g_signal_connect(g_accel, "measurement", G_CALLBACK(on_accel_measurement), NULL);
		}
	}

	if (!ssc_sensor_gyroscope_open_sync(g_gyro, NULL, &err)) {
		fprintf(stderr, "u880-gyro: gyro open failed: %s\n", err ? err->message : "?");
		g_clear_error(&err);
		return;
	}
	if (g_accel) {
		if (!ssc_sensor_accelerometer_open_sync(g_accel, NULL, &err))
			g_clear_error(&err);
	}
	g_sensors_open = TRUE;
	fprintf(stderr, "u880-gyro: IMU sensors opened (active)\n");
	fflush(stderr);
}

static void sensors_close(void)
{
	if (!g_sensors_open)
		return;
	if (g_gyro)
		ssc_sensor_gyroscope_close_sync(g_gyro, NULL, NULL);
	if (g_accel)
		ssc_sensor_accelerometer_close_sync(g_accel, NULL, NULL);
	g_sensors_open = FALSE;
	fprintf(stderr, "u880-gyro: IMU sensors closed (idle, 0 mW)\n");
	fflush(stderr);
}

static gboolean on_udp_readable(gint fd, GIOCondition cond, gpointer ud)
{
	(void)cond; (void)ud;
	uint8_t buf[256];
	struct sockaddr_in src;
	socklen_t slen = sizeof(src);
	ssize_t n = recvfrom(fd, buf, sizeof(buf), 0, (struct sockaddr *)&src, &slen);
	if (n < 20 || memcmp(buf, "DSUC", 4) != 0)
		return G_SOURCE_CONTINUE;

	uint32_t msg_type = get_le32(buf + 16);
	if (msg_type == DSU_MSG_VERSION) {
		uint8_t resp[22];
		memset(resp, 0, sizeof(resp));
		put_le32(resp + 16, DSU_MSG_VERSION);
		put_le16(resp + 20, DSU_PROTOCOL_VER);
		dsu_finalize_and_send(resp, sizeof(resp), &src);
	} else if (msg_type == DSU_MSG_PORTS && n >= 24) {
		uint32_t count = get_le32(buf + 20);
		if (count > 4) count = 4;
		for (uint32_t i = 0; i < count && (size_t)(24 + i) < (size_t)n; i++) {
			uint8_t slot = buf[24 + i];
			uint8_t resp[32];
			memset(resp, 0, sizeof(resp));
			put_le32(resp + 16, DSU_MSG_PORTS);
			resp[20] = slot;
			if (slot == 0) {
				resp[21] = 2; /* connected */
				resp[22] = 2; /* full gyro */
				resp[23] = 1; /* USB/internal */
				resp[24] = 0x00; resp[25] = 0x08; resp[26] = 0x80;
				resp[27] = 0x00; resp[28] = 0x00; resp[29] = 0x01;
				resp[30] = 0x05;
			}
			dsu_finalize_and_send(resp, sizeof(resp), &src);
		}
	} else if (msg_type == DSU_MSG_PADDATA) {
		g_client_addr = src;
		g_has_client = TRUE;
		g_client_last_us = g_get_monotonic_time();
		if (!g_sensors_open)
			sensors_open();
		dsu_send_pad_data();
	}
	return G_SOURCE_CONTINUE;
}

static gboolean on_idle_timer(gpointer ud)
{
	(void)ud;
	if (g_has_client && (g_get_monotonic_time() - g_client_last_us) > CLIENT_TIMEOUT_US) {
		g_has_client = FALSE;
		sensors_close();
	}
	return G_SOURCE_CONTINUE;
}

static gboolean on_signal(gpointer ud)
{
	(void)ud;
	if (g_loop)
		g_main_loop_quit(g_loop);
	return G_SOURCE_REMOVE;
}

int main(int argc, char **argv)
{
	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--evdev") == 0)
			g_evdev_mode = TRUE;
	}

	g_loop = g_main_loop_new(NULL, FALSE);
	g_unix_signal_add(SIGINT, on_signal, NULL);
	g_unix_signal_add(SIGTERM, on_signal, NULL);

	if (g_evdev_mode) {
		g_uinput_fd = uinput_create_imu();
		if (g_uinput_fd < 0)
			return 1;
		sensors_open();
		fprintf(stderr, "u880-gyro: streaming 6-axis IMU on uinput (U880 6-Axis IMU)\n");
	} else {
		g_udp_fd = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0);
		if (g_udp_fd < 0) {
			perror("socket");
			return 1;
		}
		int one = 1;
		setsockopt(g_udp_fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
		struct sockaddr_in bind_addr;
		memset(&bind_addr, 0, sizeof(bind_addr));
		bind_addr.sin_family = AF_INET;
		bind_addr.sin_port = htons(DSU_PORT);
		bind_addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		if (bind(g_udp_fd, (struct sockaddr *)&bind_addr, sizeof(bind_addr)) < 0) {
			perror("bind 127.0.0.1:26760");
			return 1;
		}
		g_unix_fd_add(g_udp_fd, G_IO_IN, on_udp_readable, NULL);
		g_timeout_add_seconds(2, on_idle_timer, NULL);
		fprintf(stderr, "u880-gyro: DSU motion server listening on 127.0.0.1:%d (on-demand)\n", DSU_PORT);
	}
	fflush(stderr);

	g_main_loop_run(g_loop);

	sensors_close();
	if (g_gyro) g_object_unref(g_gyro);
	if (g_accel) g_object_unref(g_accel);
	if (g_udp_fd >= 0) close(g_udp_fd);
	if (g_uinput_fd >= 0) {
		ioctl(g_uinput_fd, UI_DEV_DESTROY);
		close(g_uinput_fd);
	}
	g_main_loop_unref(g_loop);
	return 0;
}
