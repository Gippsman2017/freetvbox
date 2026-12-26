#ifndef FREETVBOX_WEB_MCP_ACTIONS_H
#define FREETVBOX_WEB_MCP_ACTIONS_H

#include "mcp_call.h"

int mcp_whats_on(struct mcp_call *call);
int mcp_search_guide(struct mcp_call *call);
int mcp_list_bookings(struct mcp_call *call);
int mcp_list_recordings(struct mcp_call *call);
int mcp_list_own_media(struct mcp_call *call);
int mcp_tv_state(struct mcp_call *call);
int mcp_box_status(struct mcp_call *call);
int mcp_record_programme(struct mcp_call *call);
int mcp_record_time_span(struct mcp_call *call);
int mcp_change_booking(struct mcp_call *call);
int mcp_change_recording(struct mcp_call *call);
int mcp_delete_recording(struct mcp_call *call);
int mcp_set_reminder(struct mcp_call *call);
int mcp_change_favourites(struct mcp_call *call);
int mcp_change_settings(struct mcp_call *call);
int mcp_add_stream(struct mcp_call *call);
int mcp_play_on_tv(struct mcp_call *call);
int mcp_control_playback(struct mcp_call *call);
int mcp_set_power(struct mcp_call *call);
int mcp_show_message(struct mcp_call *call);
int mcp_press_key(struct mcp_call *call);

#endif
