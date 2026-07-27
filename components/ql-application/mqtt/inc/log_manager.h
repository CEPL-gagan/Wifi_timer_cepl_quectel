/**  
  @file
 mqtt_demo.h

  @brief
  This file provides the definitions for datacall demo, and declares the 
  API functions.

*/
/*============================================================================
  Copyright (c) 2020 Quectel Wireless Solution, Co., Ltd.  All Rights Reserved.
  Quectel Wireless Solution Proprietary and Confidential.
 =============================================================================*/
/*===========================================================================

                        EDIT HISTORY FOR MODULE

This section contains comments describing changes made to the module.
Notice that changes are listed in reverse chronological order.


WHEN        WHO            WHAT, WHERE, WHY
----------  ------------   ----------------------------------------------------

=============================================================================*/

#ifndef LOG_DEMO_H
#define LOG_DEMO_H
#include <stdint.h>
#include <stdbool.h>
#include "ql_fs.h"
	
#ifdef __cplusplus
		extern "C" {
#endif
 typedef struct {
    uint8_t sec;      // 0–59
    uint8_t min;      // 0–59
    uint8_t hour;     // 1–12 (12h) or 0–23 (24h)
    uint8_t day;      // 1–31
    uint8_t month;    // 1–12
    uint8_t year;     // 0–99
    uint8_t weekday; // 0–6
    uint8_t am_pm;    // RTC_AM / RTC_PM (only in 12h)
} rtc_time_t;

typedef struct {
    rtc_time_t timestamp;
    uint8_t  event_type;
    uint8_t  fault_code;
    uint16_t duration_s;
    uint16_t  res_run;
    uint16_t  res_pause;
    uint16_t  res_monitor1;
    uint16_t  res_monitor2;
    double lat;
    double lon;
} log_entry_t;

double sender_lat;
double sender_lon;

typedef enum {
    LOG_RUN_START   = 0x01,
    LOG_PAUSE_START  = 0x02,
    LOG_FAULT       = 0x03,
    LOG_SETTINGS_EXIT       = 0x04,
    LOG_IGNITION_ON       = 0x05,
    LOG_IGNITION_OFF       = 0x06,
} log_event_t;

typedef struct {
    uint16_t run_time;
    uint16_t pause_time;
    uint16_t monitor_time1;
    uint16_t monitor_time2;
} log_settings_t; 	

extern char g_ble_name[32];

void mqtt_log_write_and_send(log_event_t event, uint8_t fault_code,uint16_t duration_s, log_settings_t *settings);
void settings_update(uint16_t run_time,uint16_t pause_time,uint16_t mon_time1,uint16_t mon_time2,uint16_t grease);
#ifdef __cplusplus
		}/*"C" */
#endif
		
#endif   /*DATACALL_DEMO_H*/

