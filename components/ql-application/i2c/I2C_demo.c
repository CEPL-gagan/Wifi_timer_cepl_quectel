/**  @file
  I2C_demo.c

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

/*===========================================================================
 * include files
 ===========================================================================*/

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "ql_api_osi.h"
#include "ql_log.h"
#include "ql_api_camera.h"
#include "ql_i2c.h"
#include "I2C_demo.h"
#include "ntp_demo.h"
/*===========================================================================
 * Macro Definition
 ===========================================================================*/

#define QL_APP_I2C_LOG_LEVEL             QL_LOG_LEVEL_INFO
#define QL_APP_I2C_LOG(msg, ...)         QL_LOG(QL_APP_I2C_LOG_LEVEL, "QL_APP_I2C", msg, ##__VA_ARGS__)
#define QL_APP_I2C_LOG_PUSH(msg, ...)    QL_LOG_PUSH("QL_APP_I2C", msg, ##__VA_ARGS__)
    
#define QL_I2C_TASK_STACK_SIZE     		1024
#define QL_I2C_TASK_PRIO          	 	APP_PRIORITY_NORMAL
#define QL_I2C_TASK_EVENT_CNT      		5

#define PCF85263A_ADDR        0x51

#define REG_SECONDS           0x01
#define REG_MINUTES           0x02
#define REG_HOURS             0x03
#define REG_DAYS              0x04
#define REG_WEEKDAYS          0x05
#define REG_MONTHS            0x06
#define REG_YEARS             0x07
#define REG_STOP_EN           0x2e
#define REG_reset			  0x2f
#define REG_100th_SEC         0x00
#define REG_OSC               0x25
#define REG_INTA_EN           0x29
#define REG_INTB_EN           0x2A
#define REG_BAT_SWITCH        0x26
#define REG_PIN_IO            0x27

#define RTC_FORMAT_24H  0
#define RTC_FORMAT_12H  0x20
#define RTC_AM              0
#define RTC_PM              1

#define OSC_STATUS_STOPPED  1   
#define OSC_STATUS_RUNNING  0 

#define OSC_BIT_MASK  (1 << 7)  

/* #define SalveAddr_w_8bit        (0x51 >> 1)
#define SalveAddr_r_8bit        (0x51 >> 1) */

ql_mutex_t rtc_mutex;
ql_task_t i2c_task = NULL;

/*reserved*/
#define SalveAddr_w_16bit       (0xff >> 1)
#define SalveAddr_r_16bit       (0xff >> 1)

#define demo_for_8bit_or_16bit  (1)       //1:test 8bit register address     0:test 16bit register address
/*===========================================================================
 * Struct
 ===========================================================================*/


/*===========================================================================
 * Enum
 ===========================================================================*/

/*===========================================================================
 * Variate
 ===========================================================================*/
 uint8_t time_format=RTC_FORMAT_24H;
 uint8_t osc_status=0;

rtc_time_t rtc_set_time;
rtc_time_t rtc_read_time;
/*===========================================================================
 * Functions
 ===========================================================================*/

static uint8_t bcd_to_dec(uint8_t val)
{
    return ((val >> 4) * 10) + (val & 0x0F);
}
static uint8_t dec_to_bcd(uint8_t val)
{
    return ((val / 10) << 4) | (val % 10);
}

ql_errcode_i2c_e validate_date_time(const rtc_time_t *t, uint8_t format)
{
	/* Check for NULL pointer */
    if (!t) return QL_I2C_INVALID_PARAM_ERR; // NULL detection
    
     /* Validate seconds and minutes */
    if (t->sec > 59 || t->min > 59) return QL_I2C_INVALID_PARAM_ERR;
    
      /* Validate day of month (1–31) */
    if (t->day == 0 || t->day > 31) return QL_I2C_INVALID_PARAM_ERR;
    
     /* Validate month (1–12) */
    if (t->month == 0 || t->month > 12) return QL_I2C_INVALID_PARAM_ERR;
    
     /* Validate weekday (0–6) */
    if (t->weekday > 6) return QL_I2C_INVALID_PARAM_ERR;

    /* Validate hour based on selected time format */
    if (format == RTC_FORMAT_12H) {
		/* 12-hour format: valid range 1–12 */
        if (t->hour == 0 || t->hour > 12) return QL_I2C_INVALID_PARAM_ERR;
        
        /* Validate AM/PM indicator */
        if (t->am_pm != RTC_AM && t->am_pm != RTC_PM)
            return QL_I2C_INVALID_PARAM_ERR;
    } else {
		 /* 24-hour format: valid range 0–23 */
        if (t->hour > 23) return QL_I2C_INVALID_PARAM_ERR;
    }
    return QL_I2C_SUCCESS;
}
ql_errcode_i2c_e start_pcf85263a(void){
	ql_errcode_i2c_e err;
	 /* Value to clear STOP_EN and restart oscillator */
	uint8_t val=0;
	err = ql_I2cWrite(i2c_2,PCF85263A_ADDR,REG_STOP_EN,&val,sizeof(val));
    if (err != QL_I2C_SUCCESS) {
        return err;
    }
    return QL_I2C_SUCCESS;	
}
ql_errcode_i2c_e stop_pcf85263a(void){
	ql_errcode_i2c_e err;
	
    /* Stop-enable command sequence for PCF85263A */
	uint8_t reset_data[3]=
	{0x01,/* STOP enable command */
	0xA4, /*reset command*/
	0x00 /*clear 100th sec-bit*/
	};
	err = ql_I2cWrite(i2c_2,PCF85263A_ADDR,REG_STOP_EN,reset_data,sizeof(reset_data));
    if (err != QL_I2C_SUCCESS) {
        return err;
    }
    return QL_I2C_SUCCESS;
}
ql_errcode_i2c_e set_time_format(uint8_t time_format)
{
    uint8_t osc;

    ql_errcode_i2c_e err = ql_I2cRead(i2c_2,PCF85263A_ADDR, REG_OSC, &osc, 1);
    if (err != QL_I2C_SUCCESS) return err;

    if (time_format == RTC_FORMAT_12H) {
        osc |= (1 << 5);   // 12h mode
    } else {
        osc &= ~(1 << 5);  // 24h mode
    }

    return ql_I2cWrite(i2c_2,PCF85263A_ADDR, REG_OSC, &osc, 1);
}
ql_errcode_i2c_e pcf85263a_set_time(const rtc_time_t *t)
{
    /* Validate input date and time */
	ql_errcode_i2c_e err = validate_date_time(t, time_format); 
    if (err != QL_I2C_SUCCESS){ 
		return err;
	}
      
    uint8_t data[7];

    data[0] = dec_to_bcd(t->sec);
    data[1] = dec_to_bcd(t->min);
    
  /* Convert hours based on selected time format */
    if(time_format == RTC_FORMAT_12H){
    uint8_t hr = dec_to_bcd(t->hour);
    /* Set or clear PM bit (bit 5) */
    if (t->am_pm == RTC_PM) {
        hr |= (1 << 5);   // PM 
    }else{
		hr &= ~(1 << 5);  // AM
	}
	/* Hours (12H format) */
    data[2] = hr;
    }else{
		 /* 24-hour format */
		data[2]= dec_to_bcd(t->hour);
	}

    data[3] = dec_to_bcd(t->day);
    data[4] = dec_to_bcd(t->weekday);
    data[5] = dec_to_bcd(t->month);
    data[6] = dec_to_bcd(t->year);
    
     /* Stop RTC oscillator before updating time registers */
     err = stop_pcf85263a();
	if(err != QL_I2C_SUCCESS) return err;
	
	/* Configure RTC hour format (12H/24H) */
	err = set_time_format(time_format);
	if(err != QL_I2C_SUCCESS) return err;
	
	/* Write time and date registers starting from SECONDS register */
    err = ql_I2cWrite(i2c_2,PCF85263A_ADDR, REG_SECONDS,data, 7);
    if (err != QL_I2C_SUCCESS) return err;
    
     /* Restart RTC oscillator */
    return start_pcf85263a(); 
}

void rtc_set_date_time(void)
{
    QL_APP_I2C_LOG( "Getting time via ntp...");
    while(ntp_time_valid == false)
    {
        ql_rtos_task_sleep_s(1);//semaphore
    }
    QL_APP_I2C_LOG( "Time synced: %04d-%02d-%02d %02d:%02d:%02d IST",
             time_for_rtc.tm_year, time_for_rtc.tm_mon , time_for_rtc.tm_mday,
             time_for_rtc.tm_hour, time_for_rtc.tm_min, time_for_rtc.tm_sec);

    rtc_set_time.sec     = time_for_rtc.tm_sec;
    rtc_set_time.min     = time_for_rtc.tm_min;
    rtc_set_time.hour    = time_for_rtc.tm_hour;
    rtc_set_time.day     = time_for_rtc.tm_mday;
    rtc_set_time.month   = time_for_rtc.tm_mon;
    rtc_set_time.year    = time_for_rtc.tm_year-2000;  
    rtc_set_time.weekday = time_for_rtc.tm_wday;
    rtc_set_time.am_pm   = RTC_AM;

    ql_rtos_mutex_lock(rtc_mutex,QL_WAIT_FOREVER);
    if (pcf85263a_set_time(&rtc_set_time) == QL_I2C_SUCCESS) {
        QL_APP_I2C_LOG( "RTC updated successfully");
    } else {
        QL_APP_I2C_LOG( "RTC set failed");
    }
    ql_rtos_mutex_unlock(rtc_mutex);
    return;

//fallback:
/*    rtc_set_time.sec     = 0;
    rtc_set_time.min     = 41;
    rtc_set_time.hour    = 18;
    rtc_set_time.day     = 29;
    rtc_set_time.month   = 05;
    rtc_set_time.year    = 26;
    rtc_set_time.weekday = 5;
    rtc_set_time.am_pm   = RTC_AM;
    pcf85263a_set_time(&rtc_set_time);*/
}
ql_errcode_i2c_e pcf85263a_get_time(rtc_time_t *t)
{

    uint8_t data[7];
    ql_errcode_i2c_e err = ql_I2cRead(i2c_2,PCF85263A_ADDR, REG_SECONDS, data, 7);
    if (err != QL_I2C_SUCCESS) return err;
    uint8_t sec_raw = data[0];
    osc_status = (sec_raw & (1 << 7)) ? OSC_STATUS_STOPPED : OSC_STATUS_RUNNING;
    t->sec  = bcd_to_dec(data[0] & 0x7F);
    t->min  = bcd_to_dec(data[1] & 0x7F);

    uint8_t hr_raw = data[2];
    t->am_pm = (hr_raw & (1 << 5)) ? RTC_PM : RTC_AM;
    t->hour  = bcd_to_dec(hr_raw & 0x3F);//1F for 12 hr

    t->day     = bcd_to_dec(data[3] & 0x3F);
    t->weekday = bcd_to_dec(data[4] & 0x07);
    t->month   = bcd_to_dec(data[5] & 0x1F);
    t->year    = bcd_to_dec(data[6]);

    return QL_I2C_SUCCESS;
}
rtc_time_t rtc_get_date_time(void)
{
	rtc_time_t empty = {0};
	ql_rtos_mutex_lock(rtc_mutex,QL_WAIT_FOREVER);
    ql_errcode_i2c_e err = pcf85263a_get_time(&rtc_read_time);
     ql_rtos_mutex_unlock(rtc_mutex);
    if (err != QL_I2C_SUCCESS) {
        QL_APP_I2C_LOG( "RTC read failed");
        return empty;
    }

   if (time_format == RTC_FORMAT_12H) {
    QL_APP_I2C_LOG(
        "Time: %02d:%02d:%02d %s  Date: %02d/%02d/20%02d  WDay: %d  Oscillator: %s",
        rtc_read_time.hour,
        rtc_read_time.min,
        rtc_read_time.sec,
        (rtc_read_time.am_pm == RTC_PM) ? "PM" : "AM",
        rtc_read_time.day,
        rtc_read_time.month,
        rtc_read_time.year,
        rtc_read_time.weekday,
        (osc_status == OSC_STATUS_RUNNING) ? "RUNNING" : "STOPPED");
    } else {
        QL_APP_I2C_LOG(
            "Time: %02d:%02d:%02d  Date: %02d/%02d/20%02d  WDay:%d  Oscillator: %s",
            rtc_read_time.hour, rtc_read_time.min, rtc_read_time.sec,
            rtc_read_time.day, rtc_read_time.month, rtc_read_time.year, rtc_read_time.weekday,
            (osc_status == OSC_STATUS_RUNNING) ? "RUNNING" : "STOPPED");
    }
    return rtc_read_time;
}
void pcf85236_rtc_init()
{
    uint8_t read_data = 0;
    QL_APP_I2C_LOG("I2C read_data = 0x%x", read_data);
    ql_errcode_i2c_e err=ql_I2cRead(i2c_2, PCF85263A_ADDR, REG_SECONDS, &read_data, 1);
    if(err==QL_I2C_SUCCESS)
    {
        QL_APP_I2C_LOG("I2C read_data = 0x%x", read_data);
    }
    
    read_data &= ~OSC_BIT_MASK;
    err=ql_I2cWrite(i2c_2, PCF85263A_ADDR, REG_SECONDS, &read_data, 1);
    if(err==QL_I2C_SUCCESS)
    {
        QL_APP_I2C_LOG("I2C wrote");
    }
}

void ql_i2c_demo_thread(void *param)
{
#if demo_for_8bit_or_16bit
    /*test 8bit register address*/
    ql_rtos_mutex_create(&rtc_mutex);
    ql_I2cInit(i2c_2, STANDARD_MODE);
    pcf85236_rtc_init();
    rtc_set_date_time();
/*     while(1)
    {
        rtc_get_date_time();
    
        ql_rtos_task_sleep_s(7); 
    } */

 
#else

    /*test 16bit register address*/
    uint8_t read_data = 0;
    uint8_t data = 0xff;
    
    /*set i2c pin function*/
    ql_pin_set_func(41, 0);
    ql_pin_set_func(42, 0);
    
    ql_I2cInit(i2c_1, STANDARD_MODE);
    while(1)
    {
        QL_APP_I2C_LOG("I2C read_data = 0x%x", read_data);
        ql_I2cRead_16bit_addr(i2c_1, SalveAddr_r_16bit, 0xffff, &read_data, 1);
        QL_APP_I2C_LOG("I2C read_data = 0x%x", read_data);
        ql_I2cWrite_16bit_addr(i2c_1, SalveAddr_w_16bit, 0xffff, &data, 1);
        read_data = 0;
        ql_rtos_task_sleep_ms(200); 
    }

#endif
    ql_rtos_task_delete(i2c_task);

}

void ql_i2c_demo_init(void)
{
    QlI2CStatus err = QL_OSI_SUCCESS;
    
        
    err = ql_rtos_task_create(&i2c_task, QL_I2C_TASK_STACK_SIZE, QL_I2C_TASK_PRIO, "I2C DEMO", ql_i2c_demo_thread, NULL, QL_I2C_TASK_EVENT_CNT);
    if (err != QL_OSI_SUCCESS)
    {
        QL_APP_I2C_LOG("i2ctest1 demo task created failed");
    }
}


