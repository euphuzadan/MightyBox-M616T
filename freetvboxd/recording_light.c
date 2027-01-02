#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "recording_light.h"
#include "recording_light_rules.h"

int yhw_M616T_IR_LED(int state);
int yhw_M616T_NET_ON_LED(int state);
int yhw_M616T_NET_OFF_LED(int state);
int yhw_M616T_Pwr_ON_LED(int state);
int yhw_M616T_Standby_LED(int state);
int yhw_board_readRegister(uint32_t address, uint32_t *value);

#define GPIO_DATA_REGISTER 0x0040a624U
#define AON_GPIO_DATA_REGISTER 0x00417404U
#define IR_BIT 6
#define NET_OFF_BIT 10
#define NET_ON_BIT 16
#define STANDBY_BIT 0
#define POWER_ON_BIT 1
#define NAME_BYTES 16

struct led_call {
  const char *name;
  const char *vendor_name;
  int (*call)(int state);
  int highest_state;
};

static const struct led_call led_calls[] = {
  {"ir", "yhw_M616T_IR_LED", yhw_M616T_IR_LED, 3},
  {"net-on", "yhw_M616T_NET_ON_LED", yhw_M616T_NET_ON_LED, 1},
  {"net-off", "yhw_M616T_NET_OFF_LED", yhw_M616T_NET_OFF_LED, 1},
  {"power-on", "yhw_M616T_Pwr_ON_LED", yhw_M616T_Pwr_ON_LED, 1},
  {"standby", "yhw_M616T_Standby_LED", yhw_M616T_Standby_LED, 1},
};

static pthread_mutex_t light_lock = PTHREAD_MUTEX_INITIALIZER;
static struct recording_light_view shown;
static int shown_known;

static void apply_step(const struct recording_light_step *step);
static const struct led_call *find_led_call(const char *name);
static size_t describe_registers(char *out, size_t size);
static int bit(uint32_t value, int position);

void recording_light_update(int recording, int standing_by) {
  const struct recording_light_view wanted = {
    RECORDING_LIGHT_IR, recording != 0, standing_by != 0,
  };
  pthread_mutex_lock(&light_lock);
  if (!shown_known) {
    shown = (struct recording_light_view){wanted.light, !wanted.recording, wanted.standing_by};
  }
  shown_known = 1;
  struct recording_light_step steps[RECORDING_LIGHT_MOST_STEPS];
  const int count = recording_light_steps(&shown, &wanted, steps);
  for (int i = 0; i < count; i++) apply_step(&steps[i]);
  shown = wanted;
  pthread_mutex_unlock(&light_lock);
}

void network_light_update(const struct ui_network *network, int standing_by) {
  const int connected = network->kind != UI_NETWORK_NONE && network->address[0];
  const int wanted = connected && !standing_by;
  uint32_t gpio = 0;
  pthread_mutex_lock(&light_lock);
  const int readable = yhw_board_readRegister(GPIO_DATA_REGISTER, &gpio) == 0;
  const int right = bit(gpio, NET_ON_BIT) == wanted && !bit(gpio, NET_OFF_BIT);
  if (readable && !right) {
    const int rc = yhw_M616T_NET_ON_LED(wanted);
    printf("FREETVBOXD NETWORK_LIGHT ON=%d RC=%d\n", wanted, rc);
  }
  pthread_mutex_unlock(&light_lock);
}

void recording_light_led_experiment(const char *path, char *out, size_t size) {
  char name[NAME_BYTES] = "";
  int state = -1;
  const int fields = sscanf(path, "/experiment/led?call=%15[a-z-]&arg=%d", name, &state);
  const int reading = fields >= 1 && !strcmp(name, "read");
  const struct led_call *led = fields == 2 ? find_led_call(name) : NULL;
  pthread_mutex_lock(&light_lock);
  size_t used = 0;
  if (reading) {
    used = (size_t)snprintf(out, size, "LED READ ");
  } else if (!led) {
    used = (size_t)snprintf(out, size, "LED REFUSED reason=unknown_call "
      "(use call=ir|net-on|net-off|power-on|standby&arg=0|1, ir also 2|3, or call=read) ");
  } else if (state < 0 || state > led->highest_state) {
    used = (size_t)snprintf(out, size, "LED REFUSED reason=arg_out_of_range call=%s highest=%d ",
      led->name, led->highest_state);
  } else {
    const int rc = led->call(state);
    used = (size_t)snprintf(out, size, "LED CALLED %s(%d) rc=%d ", led->vendor_name, state, rc);
  }
  if (used < size) describe_registers(out + used, size - used);
  pthread_mutex_unlock(&light_lock);
}

static void apply_step(const struct recording_light_step *step) {
  const struct led_call *led = find_led_call(recording_light_name(step->light));
  if (!led) return;
  const int rc = led->call(step->on);
  printf("FREETVBOXD RECORDING_LIGHT %s ON=%d RC=%d\n", led->name, step->on, rc);
}

static const struct led_call *find_led_call(const char *name) {
  for (size_t i = 0; i < sizeof led_calls / sizeof led_calls[0]; i++) {
    if (!strcmp(led_calls[i].name, name)) return &led_calls[i];
  }
  return NULL;
}

static size_t describe_registers(char *out, size_t size) {
  uint32_t gpio = 0;
  uint32_t aon = 0;
  const int gpio_rc = yhw_board_readRegister(GPIO_DATA_REGISTER, &gpio);
  const int aon_rc = yhw_board_readRegister(AON_GPIO_DATA_REGISTER, &aon);
  const int written = snprintf(out, size,
    "gpio=0x%08x rc=%d ir=%d net_on=%d net_off=%d aon=0x%08x rc=%d power_on=%d standby=%d\n",
    gpio, gpio_rc, bit(gpio, IR_BIT), bit(gpio, NET_ON_BIT), bit(gpio, NET_OFF_BIT), aon, aon_rc,
    bit(aon, POWER_ON_BIT), bit(aon, STANDBY_BIT));
  return written < 0 ? 0 : (size_t)written;
}

static int bit(uint32_t value, int position) {
  return (int)((value >> position) & 1U);
}
