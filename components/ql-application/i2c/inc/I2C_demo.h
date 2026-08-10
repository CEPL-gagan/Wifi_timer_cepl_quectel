/**  @file
  I2C_demo.h

  @brief
  This file is demo of I2C.

*/

/*================================================================
  Copyright (c) 2020 Quectel Wireless Solution, Co., Ltd.  All Rights Reserved.
  Quectel Wireless Solution Proprietary and Confidential.
=================================================================*/
/*=================================================================

                        EDIT HISTORY FOR MODULE

This section contains comments describing changes made to the module.
Notice that changes are listed in reverse chronological order.

WHEN              WHO         WHAT, WHERE, WHY
------------     -------     -------------------------------------------------------------------------------

=================================================================*/

#ifndef _I2C_DEMO_H
#define _I2C_DEMO_H
#include "log_manager.h"
#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * include files
 ===========================================================================*/

/*===========================================================================
 * Macro Definition
 ===========================================================================*/

typedef int    QlI2CStatus;
typedef void * ql_task_t;
extern uint16_t pcf_state;
extern ql_task_t i2c_task;
extern volatile uint16_t pcf_state_copied;
extern rtc_time_t rtc_time_1s;
extern ql_mutex_t rtc_mutex;
extern ql_sem_t sw_ready_sem;
extern volatile uint16_t value_left_updater;
extern volatile uint16_t value_right_updater;
// Individual letter patterns
#define PAT__   0x40   // -
#define PAT_r   0x50   // r
#define PAT_t   0x78   // t
#define PAT_P   0x73   // P
#define PAT_S   0x6D   // S
#define PAT_H   0x76   // H
#define PAT_n   0x54   // n
#define PAT_m   0x15   // m as per standard ssd m value, does not look like m
#define PAT_L   0x38   //L
#define PAT_1   0x30   //1
#define PAT_2   0x5B   //1
#define PAT_3   0x4F   //1
#define PAT_4   0x66   //1
#define PAT_5   0x6D   //1
#define PAT_7   0x07   //1
#define PAT_8   0x7F  //1
#define PAT_9   0x6F   //1
#define PAT_6   0x7D   //1
#define PAT_E   0x79   //1
#define PAT_c   0x58   //1
#define PAT_d   0x5E   //1
/*===========================================================================
 * Struct
 ===========================================================================*/

/*===========================================================================
 * Enum
 ===========================================================================*/
typedef enum {
	  SSD_SETTING_NONE,
    SSD_SETTING_RT, 
    SSD_SETTING_PT, 
    SSD_SETTING_M1,
    SSD_SETTING_M2,
    SSD_SETTING_HR,
    SSD_SETTING_MIN,
    SSD_SETTING_L1,
    SSD_SETTING_L2,
    SSD_SETTING_LL,
    SSD_SETTING_E1,
    SSD_SETTING_E6,
    SSD_SETTING_MANUAL,
    SSD_SETTING_SE,
    SSD_SETTING_E2,
    SSD_SETTING_E3,
    SSD_SETTING_E4,
    SSD_SETTING_E5,
    SSD_SETTING_E7,
    SSD_SETTING_E8,
    SSD_SETTING_E9,
} ssd_setting_t;
typedef enum { SSD_BLINK_NONE, SSD_BLINK_LEFT, SSD_BLINK_RIGHT } ssd_blink_t;


/*===========================================================================
 * Variate
 ===========================================================================*/
 
/*===========================================================================
 * Functions
 ===========================================================================*/
rtc_time_t rtc_get_date_time(void);
void ql_i2c_demo_init(void);
uint16_t PCF8575_Read(void);
void PCF8575_Write(uint16_t value);
void ssd_set_setting(ssd_setting_t setting);
void ssd_set_setting_mode(bool enable);
void ssd_set_display_val(uint8_t val);
void ssd_set_blink(ssd_blink_t b);
#ifdef __cplusplus
    } /*"C" */
#endif
    
#endif /* _I2C_DEMO_H */
