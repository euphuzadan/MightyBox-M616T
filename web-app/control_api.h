#ifndef FREETVBOX_WEB_CONTROL_API_H
#define FREETVBOX_WEB_CONTROL_API_H

#include <stdint.h>
#include "api.h"
#include "http.h"

void control_api_configure(const struct api_config *config);
int control_api_power(int client);
int control_api_set_power(int client, const struct http_request *request);
int control_api_settings(int client);
int control_api_change_settings(int client, const struct http_request *request);
int control_api_restart(int client);
int control_api_update_guide(int client);
int control_api_channel_scan(int client);
int control_api_signal(int client);
int control_api_check_status(int client);
int control_api_internet_speed(int client, const struct http_request *request);
int control_api_sleep_timer(int client, const struct http_request *request);
int control_api_reminders(int client);
int control_api_add_reminder(int client, const struct http_request *request);
int control_api_remove_reminder(int client, const char *event_id);
int control_api_favourites(int client, const struct http_request *request);
int control_api_streams(int client, const struct http_request *request, const char *route);
int control_api_audio(int client);
int control_api_choose_audio(int client, const struct http_request *request);
int control_api_watch(int client, const struct http_request *request);
int control_api_parental(int client);
int control_api_change_parental(int client, const struct http_request *request);
int control_api_kids_menu(int client, const struct http_request *request);
int control_api_kids_menu_action(int client, const struct http_request *request,
  const char *action);
int control_api_record_by_time(int client, const struct http_request *request);
int control_api_check_by_time(int client, const struct http_request *request);
void control_api_lock_favourites(void);
void control_api_unlock_favourites(void);
cJSON *control_api_reminder_for_event(uint32_t event_id, int *status, const char **problem);
int control_api_recording_locked(int client, const char *uuid);

#endif
