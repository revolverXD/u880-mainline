/*
 * u880-hall-lid: expose the Qualcomm ADSP SSC ROHM bu52053nvx Hall Effect
 * sensor ("hall", SUID "ROHM HALL 52053") as a standard Linux uinput EV_SW /
 * SW_LID switch so systemd-logind and Plasma/Denial automatically react to
 * magnetic tablet covers.
 *
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <linux/uinput.h>
#include <sys/ioctl.h>

#include <glib.h>
#include <glib-unix.h>
#include <gio/gio.h>
#include <libssc/libssc-sensor.h>

#define SNS_HALL_MSGID_EVENT 770

static GMainLoop *g_loop = NULL;
static SSCSensor *g_sensor = NULL;
static guint64 g_hall_lo = 0;
static guint64 g_hall_hi = 0;
static int g_uinput_fd = -1;
static int g_last_lid = -1;

static int uinput_create(void)
{
	struct uinput_setup usetup;
	int fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
	if (fd < 0) {
		fprintf(stderr, "u880-hall-lid: open /dev/uinput failed: %s\n", strerror(errno));
		return -1;
	}

	if (ioctl(fd, UI_SET_EVBIT, EV_SW) < 0 ||
	    ioctl(fd, UI_SET_SWBIT, SW_LID) < 0 ||
	    ioctl(fd, UI_SET_EVBIT, EV_SYN) < 0) {
		fprintf(stderr, "u880-hall-lid: UI_SET_* failed: %s\n", strerror(errno));
		close(fd);
		return -1;
	}

	memset(&usetup, 0, sizeof(usetup));
	usetup.id.bustype = BUS_VIRTUAL;
	usetup.id.vendor  = 0x05c6; /* Qualcomm */
	usetup.id.product = 0x0880; /* U880 */
	usetup.id.version = 1;
	snprintf(usetup.name, UINPUT_MAX_NAME_SIZE, "U880 Hall Lid Switch");

	if (ioctl(fd, UI_DEV_SETUP, &usetup) < 0 ||
	    ioctl(fd, UI_DEV_CREATE) < 0) {
		fprintf(stderr, "u880-hall-lid: UI_DEV_CREATE failed: %s\n", strerror(errno));
		close(fd);
		return -1;
	}

	return fd;
}

static void uinput_emit_lid(int closed)
{
	struct input_event ev[2];
	if (g_uinput_fd < 0 || closed == g_last_lid)
		return;

	memset(ev, 0, sizeof(ev));
	ev[0].type  = EV_SW;
	ev[0].code  = SW_LID;
	ev[0].value = closed ? 1 : 0;
	ev[1].type  = EV_SYN;
	ev[1].code  = SYN_REPORT;
	ev[1].value = 0;

	if (write(g_uinput_fd, ev, sizeof(ev)) != (ssize_t)sizeof(ev)) {
		fprintf(stderr, "u880-hall-lid: write uinput failed: %s\n", strerror(errno));
		return;
	}

	g_last_lid = closed;
	fprintf(stderr, "u880-hall-lid: SW_LID=%d (%s)\n", closed, closed ? "closed/near" : "open/far");
	fflush(stderr);
}

static void on_report(GObject *client, guint msg_id, guint64 a, guint64 b, GArray *buf, gpointer ud)
{
	(void)client;
	(void)ud;

	if (msg_id != SNS_HALL_MSGID_EVENT || !buf || buf->len < 2)
		return;
	if (!((a == g_hall_hi && b == g_hall_lo) || (a == g_hall_lo && b == g_hall_hi)))
		return;

	/*
	 * sns_hall_event protobuf:
	 *   field 1 (tag 0x08): hall_event_type (0 = FAR / open, 1 = NEAR / magnet detected)
	 *   field 2 (tag 0x10): status (accuracy)
	 */
	guint8 tag = g_array_index(buf, guint8, 0);
	guint8 val = g_array_index(buf, guint8, 1);
	if (tag == 0x08 && (val == 0 || val == 1))
		uinput_emit_lid(val == 1 ? 1 : 0);
}

static void on_open(GObject *src, GAsyncResult *res, gpointer ud)
{
	GError *err = NULL;
	(void)ud;

	if (!ssc_sensor_open_finish(SSC_SENSOR(src), res, &err)) {
		fprintf(stderr, "u880-hall-lid: ssc_sensor_open failed: %s\n",
			err ? err->message : "unknown");
		g_clear_error(&err);
		g_main_loop_quit(g_loop);
		return;
	}

	fprintf(stderr, "u880-hall-lid: listening on ADSP SSC hall sensor (SUID 0x%016lx%016lx)\n",
		(unsigned long)g_hall_hi, (unsigned long)g_hall_lo);
	fflush(stderr);
}

static void on_new(GObject *src, GAsyncResult *res, gpointer ud)
{
	GError *err = NULL;
	GObject *client = NULL;
	(void)src;
	(void)ud;

	g_sensor = ssc_sensor_new_finish(res, &err);
	if (!g_sensor) {
		fprintf(stderr, "u880-hall-lid: ssc_sensor_new(\"hall\") failed: %s\n",
			err ? err->message : "unknown");
		g_clear_error(&err);
		g_main_loop_quit(g_loop);
		return;
	}

	g_object_get(g_sensor,
		     SSC_SENSOR_UID_LOW, &g_hall_lo,
		     SSC_SENSOR_UID_HIGH, &g_hall_hi,
		     SSC_SENSOR_CLIENT, &client,
		     NULL);

	if (!client) {
		fprintf(stderr, "u880-hall-lid: no SSCClient on hall sensor\n");
		g_main_loop_quit(g_loop);
		return;
	}

	g_signal_connect(client, "report", G_CALLBACK(on_report), NULL);
	ssc_sensor_open(g_sensor, NULL, on_open, NULL);
}

static gboolean on_signal(gpointer ud)
{
	(void)ud;
	if (g_loop)
		g_main_loop_quit(g_loop);
	return G_SOURCE_REMOVE;
}

int main(void)
{
	g_uinput_fd = uinput_create();
	if (g_uinput_fd < 0)
		return 1;

	g_loop = g_main_loop_new(NULL, FALSE);
	g_unix_signal_add(SIGINT, on_signal, NULL);
	g_unix_signal_add(SIGTERM, on_signal, NULL);

	ssc_sensor_new("hall", NULL, on_new, NULL);
	g_main_loop_run(g_loop);

	if (g_uinput_fd >= 0) {
		ioctl(g_uinput_fd, UI_DEV_DESTROY);
		close(g_uinput_fd);
	}
	if (g_sensor)
		g_object_unref(g_sensor);
	g_main_loop_unref(g_loop);
	return 0;
}
