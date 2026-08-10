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
    
#define QL_I2C_TASK_STACK_SIZE     		4096
#define QL_I2C_TASK_PRIO          	 	APP_PRIORITY_NORMAL
#define QL_I2C_TASK_EVENT_CNT      		5

//the 7bit address is (address>>1)
#define PCF85263A_ADDR        0x51
#define PCF8575_ADDR          0x40
#define PCF8575_READ_ADDR          0x41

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
ql_mutex_t i2c_bus_mutex;
ql_sem_t sw_ready_sem;
ql_task_t i2c_task = NULL;
uint16_t pcf_state = 0xFFFF;
volatile uint16_t pcf_state_copied = 0xFFFF;
rtc_time_t rtc_time_1s;
static volatile uint8_t  g_val         = 0;  
static volatile bool     g_label_mode  = true; 
static volatile ssd_blink_t g_blink = SSD_BLINK_NONE;
static volatile uint32_t    g_blink_tick = 0; // increments every 10ms mux call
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

volatile uint16_t value_left_updater=0;
volatile uint16_t value_right_updater=0;

typedef struct { uint8_t left; uint8_t right; } label_pair_t;
static const label_pair_t LABEL_TABLE[] = {
	[SSD_SETTING_NONE]= { PAT__, PAT__},
    [SSD_SETTING_RT]  = { PAT_r, PAT_t },   
    [SSD_SETTING_PT]  = { PAT_P, PAT_t },   
    [SSD_SETTING_M1]  = { PAT_m, PAT_1 },   
    [SSD_SETTING_M2]  = { PAT_m, PAT_2 },   
    [SSD_SETTING_HR]  = { PAT_H, PAT_r },   
    [SSD_SETTING_MIN] = { PAT_m, PAT_n },   
    [SSD_SETTING_L1] =  { PAT_P, PAT_d },   
    [SSD_SETTING_L2] =  { PAT_S, PAT_d },  
    [SSD_SETTING_LL] =  { PAT_L, PAT_L },  
    [SSD_SETTING_E1] =  { PAT_E, PAT_1 }, 
    [SSD_SETTING_E6] =  { PAT_E, PAT_6 },   
    [SSD_SETTING_MANUAL] =  { PAT_c, PAT_t },  
    [SSD_SETTING_SE] =  { PAT_S, PAT_E },
    [SSD_SETTING_E2] =  { PAT_E, PAT_2 },
    [SSD_SETTING_E3] =  { PAT_E, PAT_3 },
    [SSD_SETTING_E4] =  { PAT_E, PAT_4 },
    [SSD_SETTING_E5] =  { PAT_E, PAT_5 },
    [SSD_SETTING_E7] =  { PAT_E, PAT_7 },
    [SSD_SETTING_E8] =  { PAT_E, PAT_8 },
    [SSD_SETTING_E9] =  { PAT_E, PAT_9 },
};
static const uint8_t SEG_NUM[10] = {
    0x3F,
    0x06,
    0x5B,
    0x4F,
    0x66,
    0x6D,
    0x7D,
    0x07,
    0x7F,
    0x6F, 
};
/*===========================================================================
 * Functions
 ===========================================================================*/
void ssd_set_setting(ssd_setting_t setting)
{
    uint8_t vlf;
    uint8_t vrf;
    if(!g_label_mode)
    {
        vlf = SEG_NUM[g_val / 10];  
        vrf = SEG_NUM[g_val % 10];
    }
    else
    {
        vlf = LABEL_TABLE[setting].left;
        vrf = LABEL_TABLE[setting].right;
    }

    uint16_t value_right = 0;
    uint16_t value_left = 0;

    // Switches HIGH
    value_left |= (1 << 5);
    value_left |= (1 << 9);
    value_left |= (1 << 10);

    value_right |= (1 << 5);
    value_right |= (1 << 9);
    value_right |= (1 << 10);

    // LEDs LOW (off if active-high, on if active-low depending on hardware)
    // P6,P7,P8 remain 0
        
    value_left |= (1 << 0);      // enable CC1 (LOW)
    value_left |= (0 << 15);
    value_right |= (0 << 1);      //enable cc2            
    value_right |= (1 << 15);

    
    
    if(vlf & (1 << 0)) value_left |= (1 << 14); //a
    else value_left &= ~(1 << 14);
    if(vlf & (1 << 1)) value_left |= (1 << 13); //b
    else value_left &= ~(1 << 13);
    if(vlf & (1 << 2)) value_left |= (1 << 12); //c
    else value_left &= ~(1 << 12);
    if(vlf & (1 << 3)) value_left |= (1 << 4); //d
    else value_left &= ~(1 << 4);
    if(vlf & (1 << 4)) value_left |= (1 << 3); //e
    else value_left &= ~(1 << 3);
    if(vlf & (1 << 5)) value_left |= (1 << 1); //f
    else value_left &= ~(1 << 1);
    if(vlf & (1 << 6)) value_left |= (1 << 2); //g
    else value_left &= ~(1 << 2);
    if(vlf & (1 << 7)) value_left |= (1 << 11); //dp
    else value_left &= ~(1 << 11);

    if(vrf & (1 << 0)) value_right |= (1 << 14); //a
    else value_right &= ~(1 << 14);
    if(vrf & (1 << 1)) value_right |= (1 << 13); //b
    else value_right &= ~(1 << 13);
    if(vrf & (1 << 2)) value_right |= (1 << 12); //c
    else value_right &= ~(1 << 12);
    if(vrf & (1 << 3)) value_right |= (1 << 4); //d
    else value_right &= ~(1 << 4);
    if(vrf & (1 << 4)) value_right |= (1 << 3); //e
    else value_right &= ~(1 << 3);
    if(vrf & (1 << 5)) value_right |= (1 << 1); //f
    else value_right &= ~(1 << 1);
    if(vrf & (1 << 6)) value_right |= (1 << 2); //g
    else value_right &= ~(1 << 2);
    if(vrf & (1 << 7)) value_right |= (1 << 11); //dp
    else value_right &= ~(1 << 11);

    value_left_updater=value_left;
    value_right_updater=value_right;

}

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
    if(ql_rtos_mutex_lock(i2c_bus_mutex,100)!=QL_I2C_SUCCESS)
    {
        QL_APP_I2C_LOG("lock write");
        return -1;
    }           
    err = ql_I2cWrite(i2c_2,PCF85263A_ADDR,REG_STOP_EN,&val,sizeof(val));
    ql_rtos_mutex_unlock(i2c_bus_mutex);
	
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
    if(ql_rtos_mutex_lock(i2c_bus_mutex,100)!=QL_I2C_SUCCESS)
    {
        QL_APP_I2C_LOG("lock write");
        return -1;
    }           
    err = ql_I2cWrite(i2c_2,PCF85263A_ADDR,REG_STOP_EN,reset_data,sizeof(reset_data));
    ql_rtos_mutex_unlock(i2c_bus_mutex);
	
    if (err != QL_I2C_SUCCESS) {
        return err;
    }
    return QL_I2C_SUCCESS;
}
ql_errcode_i2c_e set_time_format(uint8_t time_format)
{
    uint8_t osc;
    if(ql_rtos_mutex_lock(i2c_bus_mutex,100)!=QL_I2C_SUCCESS)
    {
        QL_APP_I2C_LOG("lock write");
        return -1;
    }           
    ql_errcode_i2c_e err = ql_I2cRead(i2c_2,PCF85263A_ADDR, REG_OSC, &osc, 1);
    ql_rtos_mutex_unlock(i2c_bus_mutex);
    if (err != QL_I2C_SUCCESS) return err;

    if (time_format == RTC_FORMAT_12H) {
        osc |= (1 << 5);   // 12h mode
    } else {
        osc &= ~(1 << 5);  // 24h mode
    }
    if(ql_rtos_mutex_lock(i2c_bus_mutex,100)!=QL_I2C_SUCCESS)
    {
        QL_APP_I2C_LOG("lock write");
        return -1;
    }           
    err = ql_I2cWrite(i2c_2,PCF85263A_ADDR, REG_OSC, &osc, 1);
    ql_rtos_mutex_unlock(i2c_bus_mutex);
    return err;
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
    if(ql_rtos_mutex_lock(i2c_bus_mutex,100)!=QL_I2C_SUCCESS)
    {
        QL_APP_I2C_LOG("lock write");
        return -1;
    }           
    err = ql_I2cWrite(i2c_2,PCF85263A_ADDR, REG_SECONDS,data, 7);
    ql_rtos_mutex_unlock(i2c_bus_mutex);
    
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

  //  ql_rtos_mutex_lock(rtc_mutex,QL_WAIT_FOREVER);//add some delay if not skip 
    if (pcf85263a_set_time(&rtc_set_time) == QL_I2C_SUCCESS) {
        QL_APP_I2C_LOG( "RTC updated successfully");
    } else {
        QL_APP_I2C_LOG( "RTC set failed");
    }
   // ql_rtos_mutex_unlock(rtc_mutex);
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
/*     if(ql_rtos_mutex_lock(i2c_bus_mutex,100)!=QL_I2C_SUCCESS)
    {
        QL_APP_I2C_LOG("lock write");
        return -1;
    }   */         
    ql_errcode_i2c_e err = ql_I2cRead(i2c_2,PCF85263A_ADDR, REG_SECONDS, data, 7);
   // ql_rtos_mutex_unlock(i2c_bus_mutex);
    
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
//	ql_rtos_mutex_lock(rtc_mutex,QL_WAIT_FOREVER);
    ql_errcode_i2c_e err = pcf85263a_get_time(&rtc_read_time);
  //   ql_rtos_mutex_unlock(rtc_mutex);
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
        QL_APP_I2C_LOG("hi");
/*         QL_APP_I2C_LOG(
            "Time: %02d:%02d:%02d  Date: %02d/%02d/20%02d  WDay:%d  Oscillator: %s",
            rtc_read_time.hour, rtc_read_time.min, rtc_read_time.sec,
            rtc_read_time.day, rtc_read_time.month, rtc_read_time.year, rtc_read_time.weekday,
            (osc_status == OSC_STATUS_RUNNING) ? "RUNNING" : "STOPPED"); */
    }
    return rtc_read_time;
}
void pcf85236_rtc_init()
{
    uint8_t read_data = 0;
    QL_APP_I2C_LOG("I2C read_data = 0x%x", read_data);
/*     if(ql_rtos_mutex_lock(i2c_bus_mutex,100)!=QL_I2C_SUCCESS)
    {
        QL_APP_I2C_LOG("lock write");
        return;
    }    */        
    ql_errcode_i2c_e err=ql_I2cRead(i2c_2, PCF85263A_ADDR, REG_SECONDS, &read_data, 1);
  //  ql_rtos_mutex_unlock(i2c_bus_mutex);
    
    if(err==QL_I2C_SUCCESS)
    {
        QL_APP_I2C_LOG("I2C read_data = 0x%x", read_data);
    }
    
    read_data &= ~OSC_BIT_MASK;
/*     if(ql_rtos_mutex_lock(i2c_bus_mutex,100)!=QL_I2C_SUCCESS)
    {
        QL_APP_I2C_LOG("lock write");
        return;
    }    */        
     err=ql_I2cWrite(i2c_2, PCF85263A_ADDR, REG_SECONDS, &read_data, 1);
    //ql_rtos_mutex_unlock(i2c_bus_mutex);
   
    if(err==QL_I2C_SUCCESS)
    {
        QL_APP_I2C_LOG("I2C wrote");
    }
}

void PCF8575_Write(uint16_t value)
{
    uint8_t send_data[2];
    send_data[0]=value & 0xFF;
    send_data[1]=(value>>8) & 0xFF;
    ql_errcode_i2c_e err;
 //   QlOSStatus ret;
  //  QL_APP_I2C_LOG("entered");
/*     ret=ql_rtos_mutex_lock(i2c_bus_mutex,1000);
    if (ret != QL_OSI_SUCCESS)
    {
        QL_APP_I2C_LOG("mutex lock failed ret=%d", ret);
        return;
    } */
/*     if(ql_rtos_mutex_lock(i2c_bus_mutex,1000)!=QL_I2C_SUCCESS)
    {
        QL_APP_I2C_LOG("lock write");
        return;
    }  */

    err=ql_i2c_write_slave_data(i2c_2, PCF8575_ADDR, send_data, 2);    
  //  ql_rtos_mutex_unlock(i2c_bus_mutex);
    if(err!=QL_I2C_SUCCESS)
    {
        QL_APP_I2C_LOG("I2C error1 to pcf8575");
    }
/*     ql_rtos_task_sleep_ms(1000);
    err=ql_I2cWrite(i2c_2, PCF8575_ADDR, 0x00, send_data, 2);
    if(err!=QL_I2C_SUCCESS)
    {
        QL_APP_I2C_LOG("I2C error to pcf8575");
    } */
    pcf_state = value;
}
void ssd_set_blink(ssd_blink_t b)
{
    g_blink      = b;
    g_blink_tick = 0;
}
void ssd_set_display_val(uint8_t val)
{
    if (val > 99) val = 99;
    g_val = val;
}
void ssd_set_setting_mode(bool enable)
{
    g_label_mode = enable;//true->letter else number
}
void i2c_scan(void)
{
    ql_errcode_i2c_e err;
    uint8_t dummy = 1;

    QL_APP_I2C_LOG("Scanning I2C bus...");

    for (uint8_t addr = 0x08; addr < 0x78; addr++)
    {
        err = ql_i2c_write_slave_data(i2c_2, addr, &dummy, 1);

        if (err == QL_I2C_SUCCESS)
        {
            QL_APP_I2C_LOG("Found device at 0x%02X", addr);
        }
    }

    QL_APP_I2C_LOG("Scan complete.");
}
void PCF8575_SetPin(uint8_t pin,bool value)
{
    if(value)
    {
        pcf_state |= (1 << pin);
    }
    else
    {
        pcf_state &= ~(1 << pin);
    }

    PCF8575_Write(pcf_state);
}
uint16_t PCF8575_Read(void)
{
    uint8_t rx[2];
/*     if(ql_rtos_mutex_lock(i2c_bus_mutex,100)!=QL_I2C_SUCCESS)
    {
        QL_APP_I2C_LOG("bus error");
        return 0;
    } */
        
    ql_i2c_read_slave_data(i2c_2, PCF8575_READ_ADDR, rx, 2);
  //  ql_rtos_mutex_unlock(i2c_bus_mutex);    

    return ((uint16_t)rx[1] << 8) | rx[0];
}

uint8_t PCF8575_ReadPin(uint8_t pin)
{
    uint16_t value = PCF8575_Read();

    return (value >> pin) & 1;
}
void ql_i2c_demo_thread(void *param)
{

    QL_APP_I2C_LOG("i2ctest1 thread start");
    /*test 8bit register address*/
    ql_rtos_mutex_create(&rtc_mutex);
    QlOSStatus ret;
    ret = ql_rtos_mutex_create(&i2c_bus_mutex);
/*     while(1)
    {
        ql_rtos_task_sleep_ms(10);
    } */
    QL_APP_I2C_LOG("create ret=%d mutex=%p", ret, i2c_bus_mutex);
    ql_I2cInit(i2c_2, STANDARD_MODE);
                    // ql_rtos_task_sleep_s(1);
                    // i2c_scan();
    PCF8575_Write(0x7621);
    pcf85236_rtc_init();
   // rtc_set_date_time();
    pcf_state_copied = PCF8575_Read();
    ql_rtos_semaphore_release(sw_ready_sem);
    bool tog = true;
        uint8_t sw_count=0,rtc_count=0;
while (1)
{
    ql_event_t event;    
    ql_event_wait(&event, QL_WAIT_FOREVER);

    if (event.id == 10)
    {
        g_blink_tick++;
        // 500ms on / 500ms off → period = 1000ms = 100 mux ticks
        bool blink_visible = (g_blink_tick % 80) < 50;
        if (tog)
        { 
            //PCF8575_Write(value_left_updater);//0x7621
            if (g_blink == SSD_BLINK_LEFT && !blink_visible)
            {
                PCF8575_Write(value_left_updater & ~(1 << 0)); // turn off left display
            }
            else
            {
                PCF8575_Write(value_left_updater | (1 << 0)); // turn on left display
            }
         }
        else
        {
            //PCF8575_Write(value_right_updater);//0xF634
            if (g_blink == SSD_BLINK_RIGHT && !blink_visible)
            {
                PCF8575_Write(value_right_updater & ~(1 << 15)); // turn off right display
            }
            else
            {
                PCF8575_Write(value_right_updater | (1 << 15)); // turn on right display
            }
        } 

        tog = !tog;
    
        if(++sw_count >= 5)
        {
           // pcf_state_copied = 0;
         //   sw_count=0;
            pcf_state_copied = PCF8575_Read();
        }
    
        if(++rtc_count >= 100)   // 100 x 10ms = 1 sec
        {
                rtc_count = 0;
                ql_rtos_mutex_lock(rtc_mutex, QL_WAIT_FOREVER);
                rtc_time_1s=rtc_get_date_time();
                ql_rtos_mutex_unlock(rtc_mutex);
        }
    }
}
/*     while(1)
    {
        rtc_get_date_time();
    
        ql_rtos_task_sleep_s(7); 
    } */

    ql_rtos_task_delete(i2c_task);

}

void ql_i2c_demo_init(void)
{
    QlI2CStatus err = QL_OSI_SUCCESS;
    QL_APP_I2C_LOG("i2ctest1start");
   // ql_rtos_task_create(&i2c_task1,4096,QL_I2C_TASK_PRIO,"i2c_task",i2c_task_entry,NULL,5);
    err = ql_rtos_task_create(&i2c_task, QL_I2C_TASK_STACK_SIZE, QL_I2C_TASK_PRIO, "I2C DEMO", ql_i2c_demo_thread, NULL, QL_I2C_TASK_EVENT_CNT);

    if (err != QL_OSI_SUCCESS)
    {
        QL_APP_I2C_LOG("i2ctest1 demo task created failed");
    }
}


