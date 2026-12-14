#define _GNU_SOURCE
/*
 * p105-keys -- what the iPad's buttons do.
 *
 *   side switch        what the volume buttons set: the speakers' volume, or,
 *                      switched the other way, the backlight
 *   volume up / down   one step louder / quieter, 16 steps of 4 dB, set
 *                      through the ALSA control device's ioctls: on the
 *                      iPad mini both amps ("Left/Right Speaker Volume" on
 *                      the iPadMini card), -48 dB to +12 dB and below the
 *                      first, off; on the iPad 2 the CS42L63's master
 *                      ("Master Playback Volume" on the iPad2 card, iOS's
 *                      0-62 in dB below full), -60 dB to 0 dB and below the
 *                      first, -62 dB.  Or the backlight brighter / dimmer
 *                      in 32 steps (the PMU's current DAC is exponential
 *                      already, so equal steps look equal).  Held: keeps going
 *   hold               blank immediately and lock, or wake to the lock screen
 *   home press        return home, double press opens the app switcher
 *   home while dark    wake to the lock screen
 *   two taps while dark  wake when double tap is enabled in Settings
 *                      The volume still works with the screen off
 *   home, held 0.8 s   the rotation lock on / off (/run/rotation-lock, the
 *                      file tools/desktop/autorotate.sh obeys): the
 *                      backlight dips once for on, twice for off
 *   home, 3 presses    task-killer's window (a way out of a program that
 *                      holds the screen): each press within 0.8 s of the one
 *                      before; task-killer gets SIGUSR1, or is started with
 *                      its window open if it is not running
 *
 * It takes the buttons (gpio-keys) for itself with EVIOCGRAB, so nothing else
 * acts on them -- a desktop session would otherwise offer to shut down on Hold.
 * Started by stage 2; the backlight is /sys/class/backlight/apple-pmu-wled.
 *
 * Built static by ./cascadia a5 build (like z2-boot): one C file, no libraries.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <sound/asound.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <stdbool.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "desktop/mini/home-button.h"

#define BL "/sys/class/backlight/apple-pmu-wled/"
#define OSD_FIFO "/run/cascadia-osd.fifo"
#define BITS(n) (((n) + 8 * sizeof(long) - 1) / (8 * sizeof(long)))

static int rd_int(const char *f)
{
	char b[16] = "";
	int fd = open(f, O_RDONLY), n;

	if (fd < 0)
		return -1;
	n = read(fd, b, sizeof(b) - 1);
	close(fd);
	return n > 0 ? atoi(b) : -1;
}

static void wr_int(const char *f, int v)
{
	char b[16];
	int fd = open(f, O_WRONLY);

	if (fd < 0)
		return;
	snprintf(b, sizeof(b), "%d\n", v);
	if (write(fd, b, strlen(b)) < 0)
		perror(f);
	close(fd);
}

/* The mini session owns the status strip and the two hardware-button
 * indicators. Keep the original FIFO as a fallback on other desktops. */
static bool mini_request(int request)
{
  struct sockaddr_un addr = { .sun_family = AF_UNIX,
      .sun_path = "/tmp/xdg-0/cascadia-mini.sock" };
  int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
  if (fd < 0) return false;
  bool sent = sendto(fd,&request,sizeof request,0,(void *)&addr,sizeof addr)==sizeof request;
  close(fd);
  return sent;
}

/* The optional desktop OSD reads this FIFO. Never wait for a reader: the
 * physical buttons must still work when the desktop is absent or restarting. */
static void osd_send(const char *line)
{
	int fd = open(OSD_FIFO, O_WRONLY | O_NONBLOCK | O_CLOEXEC);

	if (fd < 0)
		return;
	/* A full pipe or a disappearing reader must not delay the buttons. */
	if (write(fd, line, strlen(line)) < 0) {
		close(fd);
		return;
	}
	close(fd);
}

static void osd_notify(const char *kind, int percent)
{
	char line[40];

	percent = percent < 0 ? 0 : percent > 100 ? 100 : percent;
	if(mini_request((!strcmp(kind,"brightness")?-14300:-14100)-percent))return;
  snprintf(line, sizeof(line), "%s %d\n", kind, percent);
	osd_send(line);
}

static int has_bit(const unsigned long *b, int n)
{
	return (b[n / (8 * sizeof(long))] >> (n % (8 * sizeof(long)))) & 1;
}

/* the first event device that answers PRED */
static int find(int (*pred)(int fd), char *path, size_t len)
{
	DIR *d = opendir("/dev/input");
	struct dirent *e;
	int fd = -1;

	while (d && (e = readdir(d))) {
		if (strncmp(e->d_name, "event", 5))
			continue;
		snprintf(path, len, "/dev/input/%s", e->d_name);
		/* The locker is exec'd from this process; never pass it a grabbed
		 * button or touch fd, or a service restart cannot reclaim the device. */
		fd = open(path, O_RDONLY | O_CLOEXEC);
		if (fd >= 0 && pred(fd))
			break;
		if (fd >= 0)
			close(fd);
		fd = -1;
	}
	if (d)
		closedir(d);
	return fd;
}

static int is_buttons(int fd)
{
	char name[64] = "";

	ioctl(fd, EVIOCGNAME(sizeof(name)), name);
	return !strcmp(name, "gpio-keys");
}

static int is_touch(int fd)
{
	unsigned long abs[BITS(ABS_CNT)] = { 0 };

	ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs)), abs);
	return has_bit(abs, ABS_MT_POSITION_X);
}

static int is_p105_touch(int fd)
{
	char name[64] = "";

	ioctl(fd, EVIOCGNAME(sizeof(name)), name);
	return !strcmp(name, "S5L8940X Capacitive TouchScreen") && is_touch(fd);
}

#define STEP 64		/* of 0..2047; 64 is about 1 nit, the bottom */

#define LOCK "/run/rotation-lock"
#define HOME_HOLD_MS 800
#define LOCK_READY_MS 10000
#define HOME_TAPS 3		/* presses of Home that open task-killer's window */
#define HOME_TAP_GAP_MS 800	/* each within this of the one before */
#define TASK_KILLER "/usr/local/bin/task-killer"
#define SCREEN_LOCK "/run/cascadia-screen-locked"
#define SCREEN_READY "/run/cascadia-lock-ready"
#define SCREEN_LOCKER "/usr/local/bin/cascadia-lockscreen"
#define WAYLAND_SOCKET "/tmp/xdg-0/wayland-0"
#define DOUBLE_TAP_CONFIG "/etc/cascadia/double-tap-wake"
#define DIGITIZER_OFF "/run/cascadia-digitizer-off"
#define DIGITIZER_POWER "/usr/local/sbin/cascadia-digitizer-power"
#define Z2_SLOTS 10

static volatile sig_atomic_t blank_requested;
static volatile sig_atomic_t wake_requested;
static volatile sig_atomic_t idle_lock_requested;
static pid_t locker_child = -1;
static int locker_channel = -1;
static bool p105_touch;
static long now_ms(void);

struct tap_gesture {
	int fd, slot, x, y, start_x, start_y, first_x, first_y;
	unsigned int slots;
	long armed_at, down_at, first_up;
	bool contact, down, reject, resync;
};

static bool supports_touch_wake(void)
{
	char compatible[64] = "";
	int fd = open("/proc/device-tree/compatible", O_RDONLY | O_CLOEXEC);

	if (fd < 0)
		return false;
	ssize_t size = read(fd, compatible, sizeof(compatible) - 1);
	close(fd);
	return size > 0 && !strcmp(compatible, "apple,p105ap");
}

static bool touch_wake_enabled(void)
{
	char value[8] = "";
	int fd = open(DOUBLE_TAP_CONFIG, O_RDONLY | O_CLOEXEC);

	if (fd < 0)
		return true;
	ssize_t size = read(fd, value, sizeof(value) - 1);
	close(fd);
	return size < 0 || (strcmp(value, "0") && strcmp(value, "0\n"));
}

static void set_digitizer_power(bool on)
{
	static int desired = -1;
	static pid_t worker = -1;
	static bool pending;

	if (desired != (int)on) {
		if (on) {
			if (unlink(DIGITIZER_OFF) < 0 && errno != ENOENT)
				return;
		} else {
			int fd = open(DIGITIZER_OFF, O_WRONLY | O_CREAT | O_CLOEXEC, 0600);
			if (fd < 0)
				return;
			close(fd);
		}
		desired = on;
		pending = true;
	}
	if (worker > 0) {
		if (waitpid(worker, NULL, WNOHANG) == 0)
			return;
		worker = -1;
	}
	if (!pending)
		return;
	worker = fork();
	if (worker == 0) {
		execl(DIGITIZER_POWER, "cascadia-digitizer-power", (char *)NULL);
		_exit(127);
	}
	if (worker > 0)
		pending = false;
}

static void arm_tap_gesture(struct tap_gesture *tap, int fd)
{
	struct input_absinfo info;
	unsigned long keys[BITS(KEY_CNT)] = { 0 };
	int slots[Z2_SLOTS + 1] = { ABS_MT_TRACKING_ID };

	memset(tap, 0, sizeof(*tap));
	tap->fd = fd;
	tap->armed_at = now_ms() + 180;
	if (ioctl(fd, EVIOCGABS(ABS_X), &info) == 0)
		tap->x = info.value;
	if (ioctl(fd, EVIOCGABS(ABS_Y), &info) == 0)
		tap->y = info.value;
	if (ioctl(fd, EVIOCGABS(ABS_MT_SLOT), &info) == 0)
		tap->slot = info.value;
	if (ioctl(fd, EVIOCGKEY(sizeof(keys)), keys) == 0)
		tap->contact = has_bit(keys, BTN_TOUCH);
	if (ioctl(fd, EVIOCGMTSLOTS(sizeof(slots)), slots) == 0)
		for (int i = 0; i < Z2_SLOTS; ++i)
			if (slots[i + 1] >= 0)
				tap->slots |= 1U << i;
	/* A finger already on the glass must lift before it can begin a tap. */
	tap->down = tap->reject = tap->contact;
}

static bool tap_event(struct tap_gesture *tap, const struct input_event *ev)
{
	if (ev->type == EV_SYN && ev->code == SYN_DROPPED) {
		tap->resync = true;
		return false;
	}
	if (tap->resync) {
		if (ev->type == EV_SYN && ev->code == SYN_REPORT)
			arm_tap_gesture(tap, tap->fd);
		return false;
	}
	if (ev->type == EV_ABS) {
		if (ev->code == ABS_X)
			tap->x = ev->value;
		else if (ev->code == ABS_Y)
			tap->y = ev->value;
		else if (ev->code == ABS_MT_SLOT)
			tap->slot = ev->value;
		else if (ev->code == ABS_MT_TRACKING_ID && tap->slot >= 0 && tap->slot < Z2_SLOTS) {
			unsigned int bit = 1U << tap->slot;
			if (ev->value < 0)
				tap->slots &= ~bit;
			else
				tap->slots |= bit;
		}
	} else if (ev->type == EV_KEY && ev->code == BTN_TOUCH) {
		tap->contact = ev->value != 0;
	}
	if (ev->type != EV_SYN || ev->code != SYN_REPORT)
		return false;

	long now = now_ms();
	if (tap->contact) {
		if (!tap->down) {
			tap->down = true;
			tap->down_at = now;
			tap->start_x = tap->x;
			tap->start_y = tap->y;
			tap->reject = now < tap->armed_at;
		}
		if ((tap->slots & (tap->slots - 1)) ||
		    abs(tap->x - tap->start_x) > 150 || abs(tap->y - tap->start_y) > 150)
			tap->reject = true;
		return false;
	}
	if (!tap->down)
		return false;
	tap->down = false;
	if (tap->reject || now - tap->down_at > 240) {
		tap->first_up = 0;
		return false;
	}
	long gap = tap->down_at - tap->first_up;
	if (tap->first_up && gap >= 45 && gap <= 360 &&
	    abs(tap->start_x - tap->first_x) <= 240 && abs(tap->start_y - tap->first_y) <= 240)
		return true;
	tap->first_up = now;
	tap->first_x = tap->start_x;
	tap->first_y = tap->start_y;
	return false;
}

static void request_blank(int sig)
{
	(void)sig;
	blank_requested = 1;
}

static void request_wake(int sig)
{
	(void)sig;
	wake_requested = 1;
}

static void request_idle_lock(int sig)
{
	(void)sig;
	idle_lock_requested = 1;
}

static int lock_ready(void)
{
	int pid = rd_int(SCREEN_READY);

	return pid > 1 && pid == locker_child && kill(pid, 0) == 0;
}

static void start_locker(void)
{
	static long next_start;
	int channel[2];
	pid_t child, parent;

	if (locker_child > 0) {
		if (waitpid(locker_child, NULL, WNOHANG) == 0)
			return;
		close(locker_channel);
		locker_channel = -1;
		locker_child = -1;
		unlink(SCREEN_READY);
	}
	if (now_ms() < next_start || access(SCREEN_LOCKER, X_OK) ||
	    access(WAYLAND_SOCKET, F_OK))
		return;
	next_start = now_ms() + 2000;
	if (pipe2(channel, O_CLOEXEC | O_NONBLOCK) < 0)
		return;
	parent = getpid();
	child = fork();
	if (child == 0) {
		if (prctl(PR_SET_PDEATHSIG, SIGTERM) < 0 || getppid() != parent)
			_exit(127);
		close(channel[1]);
		if (dup2(channel[0], STDIN_FILENO) < 0)
			_exit(127);
		close(channel[0]);
		execl(SCREEN_LOCKER, "cascadia-lockscreen", "--service", (char *)NULL);
		_exit(127);
	}
	close(channel[0]);
	if (child > 0) {
		locker_child = child;
		locker_channel = channel[1];
	} else {
		close(channel[1]);
	}
}

static void notify_locker(char event)
{
	start_locker();
	if (locker_channel >= 0 && write(locker_channel, &event, 1) < 0 &&
	    errno != EPIPE && errno != EAGAIN)
		perror("p105-keys: lock screen notification");
}

static void grab_touch(int *touch)
{
	char path[300];

	if (*touch < 0) {
		*touch = find(p105_touch ? is_p105_touch : is_touch, path, sizeof(path));
		if (*touch >= 0 && (fcntl(*touch, F_SETFL, O_NONBLOCK) < 0 || ioctl(*touch, EVIOCGRAB, 1) < 0)) {
			close(*touch);
			*touch = -1;
		}
	}
}

static void mark_locked(void)
{
	int fd;

	if (access(SCREEN_LOCKER, X_OK) || access(WAYLAND_SOCKET, F_OK))
		return;
	if (access(SCREEN_LOCK, F_OK)) {
		unlink(SCREEN_READY);
		fd = open(SCREEN_LOCK, O_WRONLY | O_CREAT | O_TRUNC, 0600);
		if (fd >= 0)
			close(fd);
	}
}

static void screen_off(int *off, int *touch)
{
	if (*off)
		return;
	grab_touch(touch);
	wr_int(BL "bl_power", 4);
	*off = 1;
	mark_locked();
	notify_locker('!');
}

static void screen_on(int *off, int *touch)
{
	if (!*off)
		return;
	wr_int(BL "bl_power", 0);
	*off = 0;
	if (access(SCREEN_LOCK, F_OK) || lock_ready()) {
		if (*touch >= 0) {
			ioctl(*touch, EVIOCGRAB, 0);
			close(*touch);
			*touch = -1;
		}
	}
	notify_locker('!');
}

static void wake_when_ready(int off, long *wake_at)
{
	if (off && !*wake_at) {
		*wake_at = now_ms();
		/* The resident overlay keeps the last complete lock frame. */
		if (!lock_ready())
			notify_locker('W');
	}
}

static void abandon_locker(void)
{
	fprintf(stderr, "lock overlay failed to map; restoring touch\n");
	if (locker_child > 0)
		kill(locker_child, SIGTERM);
	unlink(SCREEN_LOCK);
	unlink(SCREEN_READY);
}

/* task-killer's window: SIGUSR1 to the running one, or one started with it
 * open */
static void task_killer(void)
{
	DIR *d = opendir("/proc");
	struct dirent *e;
	int sent = 0;

	while (d && (e = readdir(d))) {
		char path[300], comm[32] = "";
		int fd, n;

		if (e->d_name[0] < '0' || e->d_name[0] > '9')
			continue;
		snprintf(path, sizeof(path), "/proc/%s/comm", e->d_name);
		fd = open(path, O_RDONLY | O_CLOEXEC);
		if (fd < 0)
			continue;
		n = read(fd, comm, sizeof(comm) - 1);
		close(fd);
		if (n > 0 && comm[n - 1] == '\n')
			comm[n - 1] = 0;
		if (!strcmp(comm, "task-killer") && !kill(atoi(e->d_name), SIGUSR1))
			sent = 1;
	}
	if (d)
		closedir(d);
	if (!sent && !access(TASK_KILLER, X_OK)) {
		pid_t c = fork();

		if (c == 0) {
			if (fork() == 0) {
				setsid();
				execl(TASK_KILLER, "task-killer", "--show", (char *)NULL);
			}
			_exit(0);
		}
		if (c > 0)
			waitpid(c, NULL, 0);
	}
	fprintf(stderr, "home x%d: task-killer %s\n", HOME_TAPS, sent ? "signalled" : "started");
}

static long now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000L + t.tv_nsec / 1000000;
}

/*
 * The rotation lock turned over.  autorotate shows it on the panel, but
 * Home is held without looking there: the backlight dips once for on,
 * twice for off (not with the screen off).
 */
static void rotation_lock(int off, int max)
{
	int on = access(LOCK, F_OK) != 0, level = rd_int(BL "brightness"), fd;

	if (on) {
		fd = open(LOCK, O_WRONLY | O_CREAT, 0644);
		if (fd >= 0)
			close(fd);
	} else {
		unlink(LOCK);
	}
	fprintf(stderr, "rotation lock %s\n", on ? "on" : "off");
	if (off || max <= 0 || level <= 0)
		return;
	for (int i = 0; i < (on ? 1 : 2); i++) {
		wr_int(BL "brightness", level / 4 > 0 ? level / 4 : 1);
		usleep(120000);
		wr_int(BL "brightness", level);
		usleep(120000);
	}
}

/*
 * The side switch's state (SW_MUTE_DEVICE) in which the volume buttons set
 * the backlight; in the other they set the speakers.  1 is the switch's
 * pin pulled low: the position iOS calls "mute", orange showing.
 */
#define SWITCH_BACKLIGHT 1

#define VOL_STEPS 16	/* both iPads: 16 steps of 4 dB, as iOS's buttons */

/*
 * Each iPad's speakers, as its card's controls take them: step 1 is base,
 * each next step `unit` louder, and below step 1 the control's 0.
 *   iPad mini 1: both amps, 0.5 dB a unit, 204 = 0 dB, 228 = +12 dB, 0 = -102 dB
 *                (two CS35L19, sound/soc/codecs/cs35l19.c, on the iPadMini card)
 *   iPad 2:      the CS42L63's master, iOS's units: 62 = 0 dB, 1 dB a unit,
 *                0 = -62 dB (sound/soc/codecs/cs42l63.c on the iPad2 card)
 */
static const struct speakers {
	const char *card;
	const char *ctls[2];
	long base, unit;
} SPEAKERS[] = {
	{ "iPadMini", { "Left Speaker Volume", "Right Speaker Volume" }, 204 - 96, 8 },
	{ "iPad2", { "Master Playback Volume", NULL }, 62 - 60, 4 },
};

/* the control device of a card in SPEAKERS, or -1 */
static int sound_ctl(const struct speakers **sp)
{
	char path[32];

	for (int i = 0; i < 8; i++) {
		struct snd_ctl_card_info info = { 0 };
		int fd;

		snprintf(path, sizeof(path), "/dev/snd/controlC%d", i);
		fd = open(path, O_RDWR);
		if (fd < 0)
			continue;
		if (!ioctl(fd, SNDRV_CTL_IOCTL_CARD_INFO, &info))
			for (unsigned k = 0; k < sizeof(SPEAKERS) / sizeof(*SPEAKERS); k++)
				if (!strcmp((char *)info.id, SPEAKERS[k].card)) {
					*sp = &SPEAKERS[k];
					return fd;
				}
		close(fd);
	}
	return -1;
}

static int vol_get(int fd, const char *name, long *v)
{
	struct snd_ctl_elem_value e = { 0 };

	e.id.iface = SNDRV_CTL_ELEM_IFACE_MIXER;
	strncpy((char *)e.id.name, name, sizeof(e.id.name) - 1);
	if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_READ, &e))
		return -1;
	*v = e.value.integer.value[0];
	return 0;
}

static void vol_set(int fd, const char *name, long v)
{
	struct snd_ctl_elem_value e = { 0 };

	e.id.iface = SNDRV_CTL_ELEM_IFACE_MIXER;
	strncpy((char *)e.id.name, name, sizeof(e.id.name) - 1);
	e.value.integer.value[0] = v;
	if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &e))
		perror(name);
}

/*
 * One step up or down on the 0..VOL_STEPS scale (0 = the control's bottom,
 * 1 = its base, each next 4 dB louder), from the first control's level; a
 * level between two steps (set by amixer, say) goes to the nearer one in the
 * button's direction.
 */
static void vol_step(int up)
{
	const struct speakers *sp = NULL;
	int fd = sound_ctl(&sp), k;
	long v;

	if (fd < 0) {
		fprintf(stderr, "volume %s: no speakers card (", up ? "up" : "down");
		for (unsigned i = 0; i < sizeof(SPEAKERS) / sizeof(*SPEAKERS); i++)
			fprintf(stderr, "%s%s", i ? ", " : "", SPEAKERS[i].card);
		fprintf(stderr, ")\n");
		return;
	}
	if (!vol_get(fd, sp->ctls[0], &v)) {
		if (v < sp->base)
			k = up ? 1 : 0;
		else {
			k = (v - sp->base) / sp->unit + 1;	/* the step at or below */
			if (up)
				k++;
			else if ((v - sp->base) % sp->unit == 0)
				k--;
		}
		k = k < 0 ? 0 : k > VOL_STEPS ? VOL_STEPS : k;
		v = k ? sp->base + sp->unit * (k - 1) : 0;
		for (unsigned i = 0; i < sizeof(sp->ctls) / sizeof(*sp->ctls) && sp->ctls[i]; i++)
			vol_set(fd, sp->ctls[i], v);
		fprintf(stderr, "volume %s: step %d of %d (%s %ld)\n", up ? "up" : "down",
			k, VOL_STEPS, sp->card, v);
		if (!vol_get(fd, sp->ctls[0], &v))
			k = v < sp->base ? 0 : (v - sp->base + sp->unit / 2) / sp->unit + 1;
		osd_notify("volume", (k * 100 + VOL_STEPS / 2) / VOL_STEPS);
	} else {
		fprintf(stderr, "volume %s: %s has no \"%s\"\n", up ? "up" : "down", sp->card, sp->ctls[0]);
	}
	close(fd);
}

/* A short release is independent of the hold and triple-tap actions.
 * Never queue a request while the lock surface owns input. */
static void mini_home(bool switcher)
{
  if(access(SCREEN_LOCK,F_OK) != 0)
    mini_request(switcher ? -14001 : 0);
}
int main(void)
{
	char path[300];
	struct input_event ev;
	unsigned long sw[BITS(SW_CNT)] = { 0 };
	int keys, touch = -1, max, level, off, backlight_mode;
	int previous_off = -1;
	bool double_tap = false;
	struct tap_gesture tap = { .fd = -1 };
	struct home_click click = { 0 };
	long home = 0;		/* when Home went down, while it is held and has not acted */
	long last_tap = 0;	/* when Home last went down */
	long locker_wait = 0;	/* do not strand touch if the overlay cannot start */
	long wake_at = 0;	/* keep the backlight off until the overlay is ready */
	int taps = 0;		/* presses of it in a row, each within HOME_TAP_GAP_MS */

	/* The optional OSD reader can exit between FIFO open and write. */
	signal(SIGPIPE, SIG_IGN);
	signal(SIGUSR1, request_wake);
	signal(SIGUSR2, request_blank);
	signal(SIGHUP, request_idle_lock);

	/* After a large game, even the first instruction of the power-button
	 * handler can fault behind a multi-second flash commit. This static
	 * service maps under 300 KiB. Children do not inherit memory locks. */
	if (mlockall(MCL_CURRENT) < 0)
		fprintf(stderr, "p105-keys: cannot keep button handler resident: %m\n");

	for (int tries = 0; (keys = find(is_buttons, path, sizeof(path))) < 0; tries++) {
		if (tries == 30) {
			fprintf(stderr, "p105-keys: no gpio-keys device\n");
			return 1;
		}
		sleep(1);
	}
	if (ioctl(keys, EVIOCGRAB, 1))
		/* another p105-keys has them: this one would see nothing */
		fprintf(stderr, "p105-keys: the buttons are taken (another p105-keys?): %m\n");
	ioctl(keys, EVIOCGSW(sizeof(sw)), sw);
	backlight_mode = has_bit(sw, SW_MUTE_DEVICE) == SWITCH_BACKLIGHT;
	fprintf(stderr, "side switch %d: the buttons set the %s\n",
		has_bit(sw, SW_MUTE_DEVICE), backlight_mode ? "backlight" : "volume");
	max = rd_int(BL "max_brightness");
	level = rd_int(BL "brightness");
	p105_touch = supports_touch_wake() && !access(DIGITIZER_POWER, X_OK);
	off = rd_int(BL "bl_power") != 0;
	if (off)
		grab_touch(&touch);
	if (max <= 0 || level < 0)
		fprintf(stderr, "p105-keys: no backlight at " BL "\n");

	for (;;) {
		struct pollfd p[] = {
			{ .fd = keys, .events = POLLIN },
			{ .fd = -1, .events = POLLIN },
		};
		long left = home ? home + HOME_HOLD_MS - now_ms() : 1000;
		int r;

		if (blank_requested) {
			blank_requested = 0;
			wake_at = 0;
			screen_off(&off, &touch);
		}
		if (wake_requested) {
			wake_requested = 0;
			wake_when_ready(off, &wake_at);
		}
		if (idle_lock_requested) {
			idle_lock_requested = 0;
			if (access(SCREEN_LOCK, F_OK))
				screen_off(&off, &touch);
		}
		start_locker();
		if (wake_at) {
			if (access(SCREEN_LOCK, F_OK) || lock_ready()) {
				screen_on(&off, &touch);
				wake_at = 0;
			} else if (now_ms() - wake_at >= LOCK_READY_MS) {
				abandon_locker();
				screen_on(&off, &touch);
				wake_at = 0;
			} else if (left > 25) {
				left = 25;
			}
		}
		if (!off && !access(SCREEN_LOCK, F_OK) && !lock_ready()) {
			grab_touch(&touch);
			if (!locker_wait)
				locker_wait = now_ms();
			if (now_ms() - locker_wait >= LOCK_READY_MS) {
				abandon_locker();
			} else if (left > 25)
				left = 25; /* release the grab as soon as the first frame maps */
		} else {
			locker_wait = 0;
		}
		if (!off && touch >= 0 && (access(SCREEN_LOCK, F_OK) || lock_ready())) {
			ioctl(touch, EVIOCGRAB, 0);
			close(touch);
			touch = -1;
		}
		if (p105_touch) {
			if (off != previous_off) {
				previous_off = off;
				double_tap = off && touch_wake_enabled();
				tap.fd = -1;
			}
			set_digitizer_power(!off || wake_at || double_tap);
			if (off && !wake_at && double_tap) {
				grab_touch(&touch);
				if (touch >= 0) {
					if (tap.fd != touch)
						arm_tap_gesture(&tap, touch);
					p[1].fd = touch;
				}
			}
		}
		if (off || !access(SCREEN_LOCK, F_OK)) {
			click = (struct home_click){0};
			taps = 0;
			home = 0;
		} else if (click.due) {
			long remaining = (long)(click.due - now_ms());
			if (remaining < left)
				left = remaining;
		}
		r = poll(p, 2, left > 0 ? left : 0);
		if (r < 0)
			continue;
		if (r == 0) {
			if (!off && home_click_expired(&click, now_ms()))
				mini_home(false);
			if (home && now_ms() >= home + HOME_HOLD_MS) {
				rotation_lock(off, max);
				click = (struct home_click){0};
				taps = 0;
				home = 0;
			}
			continue;
		}
		if (p[1].revents & POLLIN) {
			struct input_event events[64];
			ssize_t bytes = read(touch, events, sizeof(events));

			for (ssize_t i = 0; bytes > 0 && i < bytes / (ssize_t)sizeof(ev); ++i) {
				if (tap_event(&tap, &events[i])) {
					fprintf(stderr, "p105-keys: double tap wake\n");
					wake_when_ready(off, &wake_at);
					break;
				}
			}
		}
		if (p[1].revents & (POLLERR | POLLNVAL | POLLHUP)) {
			close(touch);
			touch = tap.fd = -1;
		}
		if (!(p[0].revents & (POLLIN | POLLERR | POLLHUP | POLLNVAL)))
			continue;
		if (read(keys, &ev, sizeof(ev)) != sizeof(ev))
			break;
		if (ev.type == EV_KEY && ev.value && (ev.code == KEY_VOLUMEUP || ev.code == KEY_VOLUMEDOWN) &&
		    !backlight_mode) {
			vol_step(ev.code == KEY_VOLUMEUP);
		} else if (ev.type == EV_KEY && ev.value && (ev.code == KEY_VOLUMEUP || ev.code == KEY_VOLUMEDOWN)) {
			if (off || max <= 0)
				continue;
			level = rd_int(BL "brightness");	/* someone else may have set it */
			level += ev.code == KEY_VOLUMEUP ? STEP : -STEP;
			level = level < STEP ? STEP : level > max ? max : level;
			wr_int(BL "brightness", level);
			fprintf(stderr, "backlight %s: %d\n",
				ev.code == KEY_VOLUMEUP ? "up" : "down", level);
			int actual = rd_int(BL "brightness");
			if (actual >= 0) level = actual;
			osd_notify("brightness", (level * 100 + max / 2) / max);
		} else if (ev.type == EV_KEY && ev.value == 1 && ev.code == KEY_POWER) {
			if (off)
				wake_when_ready(off, &wake_at);
			else
				screen_off(&off, &touch);
		} else if (ev.type == EV_SW && ev.code == SW_MUTE_DEVICE) {
			int mode = ev.value == SWITCH_BACKLIGHT;

			if (mode == backlight_mode)
				continue;
			backlight_mode = mode;
			fprintf(stderr, "side switch %d: the buttons set the %s\n", ev.value,
				backlight_mode ? "backlight" : "volume");
			if (!off && !mini_request(backlight_mode ? -14501 : -14500))
				osd_send(backlight_mode ? "mode brightness\n" : "mode volume\n");
		} else if (ev.type == EV_KEY && ev.code == KEY_HOMEPAGE && ev.value != 2) {
			long t = now_ms();

			if (!ev.value && home && !off && t - home < HOME_HOLD_MS &&
			    access(SCREEN_LOCK, F_OK)) {
				if (home_click_up(&click, t))
					mini_home(true);
			}
			home = 0;
			if (!ev.value)
				continue;
			if (off) {
				taps = 0;
				click = (struct home_click){0};
				wake_when_ready(off, &wake_at);
				continue;
			}
			taps = taps && t - last_tap < HOME_TAP_GAP_MS ? taps + 1 : 1;
			last_tap = t;
			if (taps == HOME_TAPS) {
				/* (and this press is not a hold: no rotation lock) */
				taps = 0;
				click = (struct home_click){0};
				if (!off)
					task_killer();
				continue;
			}
			if (home_click_expired(&click, t - 1))
				mini_home(false);
			home_click_down(&click, t);
			home = t;
		}
	}
	perror("p105-keys: read");
	return 1;
}
