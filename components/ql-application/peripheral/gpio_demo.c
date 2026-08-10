/*=================================================================

						EDIT HISTORY FOR MODULE

This section contains comments describing changes made to the module.
Notice that changes are listed in reverse chronological order.

WHEN			  WHO		  WHAT, WHERE, WHY
------------	 -------	 -------------------------------------------------------------------------------

=================================================================*/


/*===========================================================================
 * include files
 ===========================================================================*/
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "ql_api_osi.h"
#include "ql_log.h"
#include "ql_pin_cfg.h"
#include "ql_fs.h"
#include "gpio_demo.h"
#include "i2c_demo.h"

//GPIO NUM define in ql_pin_cfg.h, and the pin function is defined in ql_pin_cfg.c
/*===========================================================================
 * Macro Definition
 ===========================================================================*/
#define QL_GPIODEMO_LOG_LEVEL             QL_LOG_LEVEL_INFO
#define QL_GPIODEMO_LOG(msg, ...)         QL_LOG(QL_GPIODEMO_LOG_LEVEL, "ql_GPIODEMO", msg, ##__VA_ARGS__)
#define QL_GPIODEMO_LOG_PUSH(msg, ...)    QL_LOG_PUSH("ql_GPIODEMO", msg, ##__VA_ARGS__)

typedef enum { Normal, Settings,Ignition,Wireless_Update }  mode_set;
static mode_set g_mode = Ignition;
typedef enum { setting_none, setting_time, setting_hr_min, setting_runtime }  setting_state_t;
static setting_state_t g_setting_state  = setting_none;
typedef enum {  state_run, state_pause, state_from_setting, state_fault } state_t;
static state_t g_state = state_run;
typedef enum { rt = 0, pt, m1, m2, cnt } time_to_set_t;
static time_to_set_t   g_time_entry     = rt;

// ── Digit-edit state ──────────────────────────────────────────────────────────
static bool    g_hr_min        = true;   // true = editing hours, false = minutes
static bool    g_editing_right = false;  // false = left digit active, true = right
 static uint8_t g_left_digit    = 0;
static uint8_t g_right_digit   = 0;
static int     g_old_hr        = 0;
static int     g_old_min       = 0; 

//static state_t g_prev_state = state_run;
ql_task_t gpio_task = NULL;
ql_task_t gpio_timer_task = NULL;
static ql_timer_t sec_timer;
static ql_timer_t sec_timer_10ms;
static volatile uint32_t g_cycle_secs = 0;
static volatile uint32_t g_cycle_m1_secs = 0;
static volatile uint32_t g_cycle_m2_secs = 0,g_settings_secs=0;
static volatile uint32_t prev_g_cycle_secs = 0;
static volatile uint32_t prev_g_cycle_m1_secs = 0;
static volatile uint32_t prev_g_cycle_m2_secs = 0;
volatile bool g_ble_update_pending = false;
static uint32_t g_run_secs      = 0;
static uint32_t g_pause_secs    = 0;
static uint32_t g_monitor_secs1 = 0;
static uint32_t g_monitor_secs2 = 0;
//these a
static bool g_limit1_signal = false;//should be made false after exitting setting ,reset and after pause is done
static bool g_limit2_signal = false;
bool low=false,high=false,low2=false,high2=false;
uint8_t error_byte=0;
uint8_t setting_error_byte=0;
bool Ignition_flag=false;
bool fault_once=true;
 ql_LvlMode  gpio_lvl;
ql_mutex_t settings_mutex;
uint16_t sw_state=0;
log_settings_t s;
typedef struct
{
    uint16_t run_time;
    uint16_t pause_time;
    uint16_t mon_time1;
    uint16_t mon_time2;    
    uint16_t grease_consumption_gm;
} app_state_t;

static app_state_t g_time =
{
    .run_time   = 1,
    .pause_time = 2,
    .mon_time1  = 0,
    .mon_time2  = 0,
    .grease_consumption_gm=4
};
typedef struct { uint8_t mask; ssd_setting_t ssd; } fault_entry_t;
const fault_entry_t FAULT_TABLE[] = {
    // Combined faults first — more specific matches before single-bit ones
    { FAULT_LL_LS1_LS2,        SSD_SETTING_E8 },   // all 4 faults
    { FAULT_LS1_LS2,    SSD_SETTING_E7 },   // LS1 + LS2
    { FAULT_LS1_LL,     SSD_SETTING_E4 },   // LS1 + low level
   // { FAULT_LS1_ITRIP,  SSD_SETTING_E5 },   // LS1 + itrip 
    { FAULT_LS2_LL,     SSD_SETTING_E3 },   // LS2 + low level
  //  { FAULT_LS2_ITRIP,  SSD_SETTING_E3 },   // LS2 + itrip
    { FAULT_LL_ITRIP,   SSD_SETTING_E2 },   // low level + itrip
    // Single faults last
    { FAULT_ITRIP,      SSD_SETTING_E1 },   // itrip only
    { FAULT_LL,         SSD_SETTING_LL },   // low level only
    { FAULT_LS1,        SSD_SETTING_L1 },   // LS1 only
    { FAULT_LS2,        SSD_SETTING_L2 },   // LS2 only
};
#define FAULT_TABLE_SIZE (sizeof(FAULT_TABLE) / sizeof(FAULT_TABLE[0]))

static void recompute_secs(void)
{
    g_run_secs      = (uint32_t)g_time.run_time      * 60;
    g_pause_secs    = (uint32_t)g_time.pause_time    * 60;
    g_monitor_secs1 = (uint32_t)g_time.mon_time1 * 60;
    g_monitor_secs2 = (uint32_t)g_time.mon_time2 * 60;
}
void settings_update(uint16_t run_time,uint16_t pause_time,uint16_t mon_time1,uint16_t mon_time2,uint16_t grease)
{
    ql_rtos_mutex_lock(settings_mutex, QL_WAIT_FOREVER);
    g_time.run_time = run_time;
    g_time.pause_time = pause_time;
    g_time.mon_time1 = mon_time1;
    g_time.mon_time2 = mon_time2;
    g_time.grease_consumption_gm = grease;
    ql_rtos_mutex_unlock(settings_mutex);
    g_ble_update_pending=true;

}
app_state_t settings_get(void)
{
    app_state_t temp;

    ql_rtos_mutex_lock(settings_mutex, QL_WAIT_FOREVER);
    temp = g_time;
    ql_rtos_mutex_unlock(settings_mutex);

    return temp;
}
void settings_save(void)
{
    int ret;
    ret = ql_nvm_fwrite("app_state",&g_time,sizeof(g_time),1);
    if(ret < 0)
    {
        QL_GPIODEMO_LOG("settings save failed\r\n");
    }
}
void settings_load(void)
{
    int ret;

    ret = ql_nvm_fread("app_state",&g_time,sizeof(g_time),1);
    if(ret < 0)
    {
        QL_GPIODEMO_LOG("settings not found, using defaults\r\n");

        g_time.run_time   = 1;
        g_time.pause_time = 2;
        g_time.mon_time1  = 0;
        g_time.mon_time2  = 0;
    }
}

void sec_timer_cb(void *ctx)
{
    g_cycle_secs++;
    g_cycle_m1_secs++;
    g_cycle_m2_secs++;
    g_settings_secs++;
}
//10ms timer callback for ssd
bool tog=true;
#define EVENT_SSD_UPDATE       10
void ssd_cb(void *ctx)
{
    ql_event_t event;

    event.id     = EVENT_SSD_UPDATE;
    event.param1 = 0;
    event.param2 = 0;
    event.param3 = 0;

    ql_rtos_event_send(i2c_task, &event);
}


/*===========================================================================
 * Variate
 ===========================================================================*/
static ql_gpio_cfg _ql_gpio_cfg[] =
{   /* gpio_num   gpio_dir     gpio_pull    gpio_lvl    */   
    {  GPIO_LOW_LEVEL_NUM,   GPIO_INPUT,   PULL_NONE,   0xff     } ,
    {  GPIO_IGN_ON_NUM,   GPIO_INPUT,  PULL_UP,        0xff },
    {  GPIO_ITRIG_NUM,   GPIO_INPUT,  PULL_NONE,        0xff },
    {  GPIO_ULS1_NUM,   GPIO_INPUT,  PULL_NONE,        0xff },
    {  GPIO_ULS2_NUM,   GPIO_INPUT,  PULL_NONE,        0xff },
    {  GPIO_MOTOR_OUT_NUM,   GPIO_OUTPUT,  0xff,        LVL_LOW } ,
    {  GPIO_FAULT_NUM,   GPIO_OUTPUT,  0xff,        LVL_LOW }   
    
};

/*===========================================================================
 * Functions
 ===========================================================================*/
void _ql_gpio_demo_init(  void)
{
    uint16_t num;
    for( num = 0; num < sizeof(_ql_gpio_cfg)/sizeof(_ql_gpio_cfg[0]); num++ )
    {
        ql_gpio_deinit(_ql_gpio_cfg[num].gpio_num);
        ql_gpio_init(_ql_gpio_cfg[num].gpio_num, _ql_gpio_cfg[num].gpio_dir, _ql_gpio_cfg[num].gpio_pull, _ql_gpio_cfg[num].gpio_lvl);
    }
}

void init_timer(ql_task_t task)
{
    ql_rtos_timer_create(&sec_timer,task,sec_timer_cb,NULL);
    ql_rtos_timer_start(sec_timer,1000,1);     // periodic timer
}
void init_timer_10ms(ql_task_t task)
{
    ql_rtos_timer_create(&sec_timer_10ms,task,ssd_cb,NULL);
    ql_rtos_timer_start(sec_timer_10ms,10,1);     // periodic timer
}
static void show_hr_min_label(void)
{
    ssd_set_setting(g_hr_min ? SSD_SETTING_HR : SSD_SETTING_MIN);
}
static const ssd_setting_t PARAM_LABEL[cnt] = {
    [rt] = SSD_SETTING_RT,
    [pt] = SSD_SETTING_PT,
    [m1] = SSD_SETTING_M1,
    [m2] = SSD_SETTING_M2,
};

static void show_param_label(void)
{
    ssd_set_setting(PARAM_LABEL[g_time_entry]);
}
static void settings_exit(void)//just to show se when pressed 
{
/* 	if(setting_error_byte & (ERR_MONITOR_TIME))
	{
		g_setting_state = setting_time;
		ssd_set_setting_mode(true);
		ssd_set_setting(SSD_SETTING_SE);	
		g_cycle_secs=0;//so that timeout does not happen until the error is cleared but it will go to timeout and come here
		ESP_LOGI(TAG,"monitor time>run time");
		return;
		
	} */
	recompute_secs();//would have already done 
	g_mode          = Normal;
	g_setting_state = setting_none;	
	ssd_set_blink(SSD_BLINK_NONE);
	ssd_set_setting_mode(true);
	ssd_set_setting(SSD_SETTING_SE);
   QL_GPIODEMO_LOG("Settings exit run=%ds pause=%ds mon1=%ds mon2=%ds",g_time.run_time * 60, g_time.pause_time * 60, g_time.mon_time1 * 60, g_time.mon_time2 * 60);
}

static void timeout_exit(void)//no need to show se
{
/* 	if(setting_error_byte & (ERR_MONITOR_TIME))
	{
		g_setting_state = setting_time;
		ssd_set_setting_mode(true);
		ssd_set_setting(SSD_SETTING_E6);
		g_cycle_secs=0;//so that timeout does not happen until the error is cleared but it will go to timeout and come here
		ESP_LOGI(TAG,"monitor time>run time");
		return;
		
	} */
	recompute_secs();
	g_mode          = Normal;
	g_setting_state = setting_none;	
	ssd_set_blink(SSD_BLINK_NONE);
	ssd_set_setting_mode(true);	
	if(Ignition_flag==true)
	{	
/* 	    if (g_prev_state == state_fault) {
	        g_state = state_fault;
	        ssd_set_setting(g_prev_ssd_state);
	        ESP_LOGI(TAG,"prev_state_fault %d",g_state);
	    } else { */
		g_state=state_from_setting;
	       
	   // }
   }
   else 
   {
	   g_mode=Ignition;		
	   ssd_set_setting(SSD_SETTING_NONE);
       prev_g_cycle_secs=0; //when ign is off restart the timer from run
       prev_g_cycle_m1_secs=0;
       prev_g_cycle_m2_secs=0;
       
		
   }
   QL_GPIODEMO_LOG( "Settings exit timeout run=%ds pause=%ds mon1=%ds mon2=%ds",g_time.run_time * 60, g_time.pause_time * 60, g_time.mon_time1 * 60, g_time.mon_time2 * 60);
}
static void handle_setting_time(void)
{
    sw_state=pcf_state_copied;
    if(!(sw_state & PIN_SW1))
    {
        QL_GPIODEMO_LOG("exit settings 1");
        ql_rtos_task_sleep_s(2);
        sw_state=pcf_state_copied;
        if(!(sw_state & PIN_SW1))
        { 
            settings_exit();      
            while(1)
            {
                sw_state = pcf_state_copied;
                if(sw_state & PIN_SW1)
                {                        
                    break;
                }
                ql_rtos_task_sleep_ms(60);
            }          
/*             if(setting_error_byte & (ERR_MONITOR_TIME))
            {
	        	ssd_set_setting(SSD_SETTING_E6);
	        	return;
	        }
	        else
	        { */
                g_state = state_from_setting;
                g_mode=Normal;
                g_setting_state = setting_none;
           // }

            QL_GPIODEMO_LOG("exitted");
            g_cycle_secs = 0;
            return;
        }        

    }
    
    if(!(sw_state & PIN_SW2))
    {            
        ql_rtos_task_sleep_ms(110);
        sw_state=pcf_state_copied;
        if(!(sw_state & PIN_SW2))
        { 
            g_cycle_secs  = 0;
            g_time_entry  = (g_time_entry + 1) % cnt;
            show_param_label();            
            QL_GPIODEMO_LOG("SW2: param to %d", g_time_entry);
        }
    }
    if(!(sw_state & PIN_SW3))
    {            
        ql_rtos_task_sleep_ms(110);
        sw_state=pcf_state_copied;
        if(!(sw_state & PIN_SW3))
        { 
            g_cycle_secs  = 0;
            g_hr_min        = true;   // always start on HR when entering
            show_hr_min_label();
            g_setting_state = setting_hr_min;                      
            QL_GPIODEMO_LOG("SW3: enter hr_min");
        }
    }
}


// ── setting_hr_min: choose Hours or Minutes ───────────────────────────────────
static void handle_setting_hr_min(void)
{
    sw_state=pcf_state_copied;
    if(!(sw_state & PIN_SW1))
    {            
        ql_rtos_task_sleep_ms(110);
        sw_state=pcf_state_copied;
        if(!(sw_state & PIN_SW1))
        { 
            g_cycle_secs    = 0;
            show_param_label();
            g_setting_state = setting_time;
            QL_GPIODEMO_LOG("SW1: back to param select");
            return;
        }
    }

    if(!(sw_state & PIN_SW2))
    {            
        ql_rtos_task_sleep_ms(110);
        sw_state=pcf_state_copied;
        if(!(sw_state & PIN_SW2))
        { 
            g_cycle_secs = 0;
            g_hr_min     = !g_hr_min;
            show_hr_min_label();
            QL_GPIODEMO_LOG("SW2: toggle  %s", g_hr_min ? "HR" : "MIN");
        }
    }

    if(!(sw_state & PIN_SW3))
    {            
        ql_rtos_task_sleep_ms(110);
        sw_state=pcf_state_copied;
        if(!(sw_state & PIN_SW3))
        { 
            g_cycle_secs = 0;

            // Load current total-minutes for this parameter
            int total_mins = 0;
            switch (g_time_entry) {
                case rt: total_mins = g_time.run_time;      break;
                case pt: total_mins = g_time.pause_time;    break;
                case m1: total_mins = g_time.mon_time1; break;
                case m2: total_mins = g_time.mon_time2; break;
                default: break;
            }
            g_old_hr  = total_mins / 60;
            g_old_min = total_mins % 60;

            uint8_t display_val = g_hr_min ? (uint8_t)g_old_hr : (uint8_t)g_old_min;
            g_left_digit    = display_val / 10;
            g_right_digit   = display_val % 10;
            g_editing_right = false;

            ssd_set_setting_mode(false);
            ssd_set_display_val(display_val);
            ssd_set_setting(SSD_SETTING_NONE);//SSD_SETTING_NUMBER
            ssd_set_blink(SSD_BLINK_LEFT);

            g_setting_state = setting_runtime;
            QL_GPIODEMO_LOG("SW3: edit %s, current=%d", g_hr_min ? "HR" : "MIN", display_val);
        }
    }
}

// ── setting_runtime: increment / switch / save digits ────────────────────────
static void handle_setting_runtime(void)
{
    // SW1 — discard, back to hr/min selection
    sw_state=pcf_state_copied;
    if(!(sw_state & PIN_SW1))
    {            
        ql_rtos_task_sleep_ms(110);
        sw_state=pcf_state_copied;
        if(!(sw_state & PIN_SW1))
        {
            g_cycle_secs    = 0;
            ssd_set_blink(SSD_BLINK_NONE);
            ssd_set_setting_mode(true);
            show_hr_min_label();
            g_setting_state = setting_hr_min;
            QL_GPIODEMO_LOG("SW1: discard, back to hr_min");
            return;
        }
    }

    // SW2 — increment active digit (no release-wait: allows hold for auto-repeat)
    if(!(sw_state & PIN_SW2))
    {            
        ql_rtos_task_sleep_ms(110);
        sw_state=pcf_state_copied;
        if(!(sw_state & PIN_SW2))
        {
            g_cycle_secs = 0;
            if (!g_editing_right) {
                int left_max   = g_hr_min ? 9 : 5;   // minutes tens max = 5
                g_left_digit   = (g_left_digit  + 1) % (left_max + 1);
            } else {
                g_right_digit  = (g_right_digit + 1) % 10;
            }
            ssd_set_display_val(g_left_digit * 10 + g_right_digit);
            ssd_set_setting(SSD_SETTING_NONE);
        }
    }

    // SW3 — move focus left→right, or on right digit: save and return
    if(!(sw_state & PIN_SW3))
    {            
        ql_rtos_task_sleep_ms(110);
        sw_state=pcf_state_copied;
        if(!(sw_state & PIN_SW3))
        {
            g_cycle_secs = 0;

            if (!g_editing_right) {
                g_editing_right = true;
                ssd_set_blink(SSD_BLINK_RIGHT);
                QL_GPIODEMO_LOG("SW3: left locked=%d, editing right", g_left_digit);
                return;
            }

            // Both digits confirmed — save
            int final_val = g_left_digit * 10 + g_right_digit;
        
            if (g_hr_min) {
                switch (g_time_entry) {
                    case rt: g_time.run_time     = final_val * 60 + g_old_min; break;
                    case pt: g_time.pause_time    = final_val * 60 + g_old_min; break;
                    case m1: g_time.mon_time1 = final_val * 60 + g_old_min; break;
                    case m2: g_time.mon_time2 = final_val * 60 + g_old_min; break;
                    default: break;
                }
            } else {
                switch (g_time_entry) {
                    case rt: g_time.run_time      = g_old_hr * 60 + final_val; break;
                    case pt: g_time.pause_time    = g_old_hr * 60 + final_val; break;
                    case m1: g_time.mon_time1 = g_old_hr * 60 + final_val; break;
                    case m2: g_time.mon_time2 = g_old_hr * 60 + final_val; break;
                    default: break;
                }
            }
/*             if(g_monitor_time1>g_run_time || g_monitor_time2>g_run_time)
            {
		    	setting_error_byte|=(ERR_MONITOR_TIME);
		    	g_settings_changed = false;
		    }
		    else 
		    { */
		    //	setting_error_byte&=~(ERR_MONITOR_TIME);
/*  		    	g_run_time_flash=g_run_time; 
                	g_pause_time_flash=g_pause_time; 
                	g_monitor_time1_flash=g_monitor_time1; 
                	g_monitor_time2_flash=g_monitor_time2;   */
                                             
                settings_save();                
                recompute_secs();
		    	s.run_time      = (uint16_t)g_time.run_time;
		    	s.pause_time    = (uint16_t)g_time.pause_time;
		    	s.monitor_time1 = (uint16_t)g_time.mon_time1;
		    	s.monitor_time2 = (uint16_t)g_time.mon_time2;   
              //  ql_rtos_task_sleep_s(3);
                mqtt_log_write_and_send(LOG_SETTINGS_EXIT, 0,0, &s);                	    	                       			
		    	//g_settings_changed = true; 
		   // }

            QL_GPIODEMO_LOG("Saved %s=%d for param %d → run=%d pause=%d m1=%d m2=%d (mins)",
                     g_hr_min ? "hr" : "min", final_val, g_time_entry,
                     g_time.run_time, g_time.pause_time, g_time.mon_time1, g_time.mon_time2);

            ssd_set_blink(SSD_BLINK_NONE);
            ssd_set_setting_mode(true);
            show_hr_min_label();
            g_setting_state = setting_hr_min;
        }
    }
}


void handle_setting_to_normal(void)
{
    //check for ign and errors 
	QL_GPIODEMO_LOG("handle_setting_to_normal");
     g_mode=Normal;
	 g_state = state_run;
	 ssd_set_setting(SSD_SETTING_RT);	 
	// mqtt_log_write_and_send(LOG_RUN_START, grease_consumption_gm, g_run_time, &s);
	 ql_gpio_set_level(GPIO_MOTOR_OUT_NUM, LVL_HIGH); 
	 g_cycle_secs=0;
     g_cycle_m1_secs=0;
     g_cycle_m2_secs=0;
     low=false;low2=false;high=false;high2=false;
     error_byte=0;
	 
}
static void handle_state_run(app_state_t *set_time)
{
    ql_gpio_get_level(GPIO_ULS1_NUM, &gpio_lvl);
    if(low==false && high==false &&  gpio_lvl == 0)
    {
        low=true;
    }
   // ql_gpio_get_level(GPIO_ULS1_NUM, &gpio_lvl);
    if(high==false && low==true && gpio_lvl==1)
    {
       // high=true;
       // g_limit1_signal=true;
        QL_GPIODEMO_LOG( "LS1 signal received");
        low=false;
        high=false;
        g_cycle_m1_secs=0;
    }
    ql_gpio_get_level(GPIO_ULS2_NUM, &gpio_lvl);
    if(low2==false && high2==false &&  gpio_lvl == 0)
    {
        low2=true;
    }
   // ql_gpio_get_level(GPIO_ULS2_NUM, &gpio_lvl);
    if(high2==false && low2==true && gpio_lvl==1)
    {
       // high2=true;
       // g_limit2_signal=true;
        QL_GPIODEMO_LOG( "LS2 signal received");
        low2=false;
        high2=false;
        g_cycle_m2_secs=0;
    }
    
    if(g_monitor_secs1>0 && g_cycle_m1_secs>=g_monitor_secs1)
    {
/*         if(!g_limit1_signal )
        { */
            QL_GPIODEMO_LOG( "LS1 timeout to fault");
            g_state  = state_fault;      
            ql_gpio_set_level(GPIO_MOTOR_OUT_NUM, LVL_LOW);     
            error_byte|=ERR_LS1;
        //  ql_gpio_get_level(GPIO_ULS2_NUM, &gpio_lvl);
            if (g_monitor_secs2>0 && !g_limit2_signal && g_cycle_m2_secs>=g_monitor_secs2 ) 
            {
                QL_GPIODEMO_LOG( "LS2 timeout to fault");	                  	        
                error_byte|=ERR_LS2;      	        
            }	
            fault_once=true;		
            return;
      //  }
/*         else
        {            
            g_limit1_signal=false;
            g_cycle_m1_secs=0;
            low=false;//remove if chandru's logic is correct
            high=false;
            QL_GPIODEMO_LOG( "LS1 round next cycle");
        } */
    }

    if(g_monitor_secs2>0 && g_cycle_m2_secs>=g_monitor_secs2)
    {
/*         if (!g_limit2_signal) 
        { */
            QL_GPIODEMO_LOG( "LS2 timeout to fault");
            g_state  = state_fault;      
            ql_gpio_set_level(GPIO_MOTOR_OUT_NUM, LVL_LOW);    
            error_byte|=ERR_LS2;
        // ql_gpio_get_level(GPIO_ULS1_NUM, &gpio_lvl);
            if (g_monitor_secs1>0 && !g_limit1_signal &&  g_cycle_m1_secs>=g_monitor_secs1 ) 
            {
                QL_GPIODEMO_LOG( "LS1 timeout to fault");	                  	        
                error_byte|=ERR_LS1;      	        
            }
            fault_once=true;		
            return;
    //    }
 /*        else
        {
            g_limit2_signal=false;
            g_cycle_m2_secs=0;
             low2=false;//remove if chandru's logic is correct
            high2=false; 
            QL_GPIODEMO_LOG( "LS2 round next cycle");
        } */
    }


    if (g_cycle_secs >= g_run_secs) 
    {
       QL_GPIODEMO_LOG("pause time started for %d seconds", g_pause_secs);
        g_state = state_pause;         
       // g_prev_state=state_pause;    
        ql_gpio_set_level(GPIO_MOTOR_OUT_NUM, LVL_LOW); 
        ssd_set_setting(SSD_SETTING_PT);      
        g_cycle_secs = 0;    
    }
	if(g_state==state_pause)
	{		
        mqtt_log_write_and_send(LOG_PAUSE_START, set_time->grease_consumption_gm,(uint16_t) set_time->pause_time, NULL);		
	}



}
static void handle_state_pause(app_state_t *set_time)
{
    if (g_cycle_secs >= g_pause_secs) {
        QL_GPIODEMO_LOG("run time started for %d seconds", g_run_secs);
        g_state         = state_run;
/*         g_limit1_signal = false;
        g_limit2_signal = false; */
        low=false;low2=false;high=false;high2=false;
        ssd_set_setting(SSD_SETTING_RT);
        ql_gpio_set_level(GPIO_MOTOR_OUT_NUM, LVL_HIGH);
        s.run_time      = (uint16_t)set_time->run_time;
		s.pause_time    = (uint16_t)set_time->pause_time;
		s.monitor_time1 = (uint16_t)set_time->mon_time1;
		s.monitor_time2 = (uint16_t)set_time->mon_time2;
        mqtt_log_write_and_send(LOG_RUN_START, set_time->grease_consumption_gm,(uint16_t) set_time->run_time, &s);
        g_cycle_secs = 0; 
        g_cycle_m1_secs=0;
        g_cycle_m2_secs=0;      
        return;//if manual is pressed at end it will remain in pause state, so return here (if button)
    }
    sw_state=pcf_state_copied;
    if(!(sw_state & PIN_SW3))
    {            
        ql_rtos_task_sleep_ms(110);
        sw_state=pcf_state_copied;
        if(!(sw_state & PIN_SW3))
        {
            QL_GPIODEMO_LOG("continous on");								
            ssd_set_setting(SSD_SETTING_MANUAL);            
            ql_gpio_set_level(GPIO_MOTOR_OUT_NUM, LVL_HIGH);
            ql_rtos_task_sleep_ms(300);
        
            while(1)
            {
                sw_state = pcf_state_copied;
                if(sw_state & PIN_SW3)
                {                        
                    break;
                }
                ql_gpio_get_level(GPIO_LOW_LEVEL_NUM, &gpio_lvl);
                if(gpio_lvl == LVL_LOW)
                {
                        QL_GPIODEMO_LOG("low level detected");
                        g_state=state_fault;
                        //g_prev_state=g_state;				
                        error_byte|=ERR_LOW_LEVEL;
                        fault_once=true;					
                        break;
                }
                ql_gpio_get_level(GPIO_ITRIG_NUM, &gpio_lvl);
                if(gpio_lvl == LVL_LOW)
                {
                        QL_GPIODEMO_LOG("I-trip triggered ");
                        g_state=state_fault;
                       // g_prev_state=g_state;				
                        error_byte|=ERR_ITRIP;
                        fault_once=true;
                        break;
                }
                ql_rtos_task_sleep_ms(10);
            }
            ssd_set_setting(SSD_SETTING_PT);		
            ql_gpio_set_level(GPIO_MOTOR_OUT_NUM, LVL_LOW);
                            
        }	  
    }  

}
static void handle_state_fault()
{
/* 	if(gpio_get_level(PIN_UIGN)==1)
	{
		return;
	} */
    if (fault_once == true)
    {
        ql_gpio_set_level(GPIO_MOTOR_OUT_NUM, LVL_LOW);
        ql_gpio_set_level(GPIO_FAULT_NUM, LVL_HIGH);     
        ssd_setting_t fault_ssd = SSD_SETTING_E1;   // fallback
        for (int i = 0; i < (int)FAULT_TABLE_SIZE; i++) {
            if ((error_byte & FAULT_TABLE[i].mask) == FAULT_TABLE[i].mask) {
                fault_ssd = FAULT_TABLE[i].ssd;
                break;
            }
        }

        //g_prev_ssd_state = fault_ssd;
        ssd_set_setting(fault_ssd);
        QL_GPIODEMO_LOG("Fault display: error_byte=0x%02X",error_byte);
        fault_once = false;
        mqtt_log_write_and_send(LOG_FAULT, error_byte, (uint16_t)0,NULL);
    }
}
//reset function
void reset()
{	
    sw_state=pcf_state_copied;
    if((!(sw_state & PIN_SW2)) && Ignition_flag==true)
    {            
        ql_rtos_task_sleep_ms(110);
        sw_state=pcf_state_copied;
        if(!(sw_state & PIN_SW2))
        {
            QL_GPIODEMO_LOG("Fault reset to run");                          
            ql_gpio_get_level(GPIO_LOW_LEVEL_NUM, &gpio_lvl);
            if(gpio_lvl == LVL_LOW)            
            {
		    	error_byte&=~(ERR_LS1|ERR_LS2|ERR_ITRIP);
		    	fault_once=true;
		    }
		    else 
		    {	
	            ql_gpio_set_level(GPIO_FAULT_NUM, LVL_LOW);   
	            g_state         = state_run;
                ssd_set_setting(SSD_SETTING_RT);	       
	 	    	//mqtt_log_write_and_send(LOG_RUN_START, grease_consumption_gm, g_run_time, &s);     
	 	    	fault_once=true;
	 	    	error_byte=0;
                ql_gpio_set_level(GPIO_MOTOR_OUT_NUM, LVL_HIGH);  
	            g_cycle_secs=0;
                g_cycle_m1_secs=0;
                g_cycle_m2_secs=0;
                low=false;low2=false;high=false;high2=false;	 	    		        	            
            
            }
        }
    }	
}
bool Go_to_settings()
{
        sw_state=pcf_state_copied;
        if(!(sw_state & PIN_SW1))
        {
            QL_GPIODEMO_LOG("settings mode 1");
            ql_rtos_task_sleep_s(2);
            sw_state=pcf_state_copied;
            if(!(sw_state & PIN_SW1))
            {
                g_cycle_secs    = 0;
                // g_prev_state    = g_state;
                g_mode          = Settings;
                g_setting_state = setting_time;                                       
                ssd_set_setting(SSD_SETTING_SE);                  
        //      show_param_label();//goes to previously exitted rt/pt/m1/m2                              
                //entered settings mode
                ql_gpio_set_level(GPIO_MOTOR_OUT_NUM, LVL_LOW);
                ql_gpio_set_level(GPIO_FAULT_NUM, LVL_LOW);
                QL_GPIODEMO_LOG("settings mode entered using sw");
               // g_settings_secs=0;
                g_mode=Settings;
                while(1)
                {
                    sw_state = pcf_state_copied;
                    if(sw_state & PIN_SW1)
                    {                        
                        break;
                    }
                    ql_rtos_task_sleep_ms(60);
                }
                return 1;
            }
        } 
	return 0;
}
static void ql_gpio_demo_thread(void *param)
{
    QL_GPIODEMO_LOG("gpio demo thread enter, param 0x%x", param);
    ql_event_t event;
    uint16_t num;
    ql_GpioDir  gpio_dir;
    ql_PullMode gpio_pull;   
    ql_errcode_gpio errq;
    errq=ql_pin_set_func(PIN_MOTOR_OUT, 4);  
    QL_GPIODEMO_LOG("errq motor out%d ", errq);    
        errq=ql_pin_set_func(PIN_FAULT_OUT, 4);
    QL_GPIODEMO_LOG("errq ft %d ", errq);    
    errq=ql_pin_set_func(PIN_LOW_LEVEL, 0);
    QL_GPIODEMO_LOG("errq ll %d ", errq);    
        errq=ql_pin_set_func(PIN_ITRIG, 4);
    QL_GPIODEMO_LOG("errq itrig %d ", errq);    
        errq=ql_pin_set_func(PIN_ULS1, 5);
    QL_GPIODEMO_LOG("errq uls1 %d ", errq);    
    errq=ql_pin_set_func(PIN_ULS2, 5);
    QL_GPIODEMO_LOG("errq uls2%d ", errq);
    errq=ql_pin_set_func(PIN_IGN_ON, 1);
    QL_GPIODEMO_LOG("errq ign %d ", errq);    
    _ql_gpio_demo_init();
    for( num = 0; num < sizeof(_ql_gpio_cfg)/sizeof(_ql_gpio_cfg[0]); num++ )
    {
        ql_gpio_get_direction(_ql_gpio_cfg[num].gpio_num, &gpio_dir);
        ql_gpio_get_pull(_ql_gpio_cfg[num].gpio_num, &gpio_pull);
        ql_gpio_get_level(_ql_gpio_cfg[num].gpio_num, &gpio_lvl);

        QL_GPIODEMO_LOG("gpio[%d] init", _ql_gpio_cfg[num].gpio_num);
        QL_GPIODEMO_LOG("gpio[%d] get dir:[%d], pull:[%d], lvl:[%d]", _ql_gpio_cfg[num].gpio_num, gpio_dir, gpio_pull, gpio_lvl);

        if(_ql_gpio_cfg[num].gpio_dir == GPIO_INPUT)
        {
            errq=ql_gpio_set_direction(_ql_gpio_cfg[num].gpio_num, GPIO_INPUT);
         //   ql_gpio_set_level(_ql_gpio_cfg[num].gpio_num, PULL_UP?LVL_HIGH:LVL_LOW);
            QL_GPIODEMO_LOG("errq 1234 %d ", errq);
        }
        else
        {
            ql_gpio_set_direction(_ql_gpio_cfg[num].gpio_num, GPIO_OUTPUT);
            ql_gpio_set_level(_ql_gpio_cfg[num].gpio_num, LVL_LOW);
        }
    }    
    ql_rtos_semaphore_wait(sw_ready_sem, QL_WAIT_FOREVER);
    ssd_set_setting(SSD_SETTING_NONE);
    init_timer(gpio_timer_task);    
    init_timer_10ms(gpio_timer_task);//let the timer run in differnt task else will block if delay is used and i2c events wont run                  
/*     while(1)
    {
        ql_rtos_task_sleep_ms(100);
    } */
    while(1)
    {
        ql_event_wait(&event, 1);          
        if (g_ble_update_pending )
	    {	    	 
	    	g_mode=Wireless_Update;	    	 
	    }
        app_state_t set_time = settings_get();//have to pass the local variables to all functions in loop so that it accesses the local variable
        switch(g_mode)
        {
            case Normal:
            {
                reset();
                if(Go_to_settings()==1)
					break;
                if(!(error_byte&ERR_LOW_LEVEL))
                {                 
                    ql_gpio_get_level(GPIO_LOW_LEVEL_NUM, &gpio_lvl);
                    if(gpio_lvl == LVL_LOW)
                    {
                        QL_GPIODEMO_LOG("LOW LEVEL");
                        g_state=state_fault;
                       // g_prev_state=g_state;				
                        error_byte|=ERR_LOW_LEVEL;
                        fault_once=true;                
                    }    
                }       
                if(!(error_byte&ERR_ITRIP))
                {     
                    ql_gpio_get_level(GPIO_ITRIG_NUM, &gpio_lvl);
                    if(gpio_lvl == LVL_LOW)
                    {
                        QL_GPIODEMO_LOG("ITRIG");
                        g_state=state_fault;
                      //  g_prev_state=g_state;				
                        error_byte|=ERR_ITRIP;
                        fault_once=true;
                    }
                }
                 ql_gpio_get_level(GPIO_IGN_ON_NUM, &gpio_lvl);
                if(gpio_lvl == LVL_LOW)//lvl_high
                {
                    QL_GPIODEMO_LOG("IGNITION OFF");
                    prev_g_cycle_secs=g_cycle_secs; 
                    prev_g_cycle_m1_secs=g_cycle_m1_secs;
                    prev_g_cycle_m2_secs=g_cycle_m2_secs;
                    ql_gpio_set_level(GPIO_MOTOR_OUT_NUM, LVL_LOW);
                    ql_gpio_set_level(GPIO_FAULT_NUM, LVL_LOW);                                   
                    g_mode = Ignition;  
                    Ignition_flag=false;                
                    mqtt_log_write_and_send(LOG_IGNITION_OFF, 0, 0, NULL);  
                    break;
                } 
                switch (g_state)
                {                 
                    case state_run:   handle_state_run(&set_time);        break;
                    case state_pause: handle_state_pause(&set_time);      break;
                    case state_fault: handle_state_fault();               break;
                    case state_from_setting:handle_setting_to_normal();   break;
                }
                break;
            }
                 
            case Settings:
            {
                if (g_cycle_secs >= 30) 
                {
                    QL_GPIODEMO_LOG( "Settings idle timeout to Normal");
                    g_mode = Normal;
                    g_state=state_run;//state_from_setting;
                    g_cycle_secs=0;
                    g_cycle_m1_secs=0;
                    g_cycle_m2_secs=0;
                    low=false;low2=false;high=false;high2=false;
                     timeout_exit();
                    break;
                }
                switch (g_setting_state)
                {
                    case setting_time:  handle_setting_time();      break; //
                    case setting_hr_min: handle_setting_hr_min();   break; //
                    case setting_runtime: handle_setting_runtime();  break;
                    case setting_none:    break;
                }
                break;                
            }                
            case Ignition:
            {
                ql_gpio_get_level(GPIO_IGN_ON_NUM, &gpio_lvl);
               if(gpio_lvl == LVL_HIGH)//lvl_low
               { 
                    QL_GPIODEMO_LOG("IGNITION ON");
                    g_mode = Normal;
                    Ignition_flag=true;
                   // g_state = g_prev_state;
                    if(g_state==state_run) 
                    {
                        ssd_set_setting(SSD_SETTING_RT);
                        ql_gpio_set_level(GPIO_MOTOR_OUT_NUM, LVL_HIGH); 
                    }                                          
                    g_cycle_secs = prev_g_cycle_secs;//initially should start from 0 so prev_g_cycle_secs this will be 0 later when ign is removed prev_g_cycle_secs=g_cycle_secs; 
                    g_cycle_m1_secs=prev_g_cycle_m1_secs;
                    g_cycle_m2_secs=prev_g_cycle_m2_secs;
                    fault_once=true;//if previously fault befor ign off,after ign off and on it should on fault,as it will be off at ign off
                    mqtt_log_write_and_send(LOG_IGNITION_ON, 0, 0, NULL); 
                    QL_GPIODEMO_LOG("lvl_high");
               }
               break;
            }
                
            case Wireless_Update:
            {
                QL_GPIODEMO_LOG("settings changed from cloud2\r\n");
/*                 prev_g_cycle_secs=g_cycle_secs; 
                prev_g_cycle_m1_secs=g_cycle_m1_secs;
                prev_g_cycle_m2_secs=g_cycle_m2_secs; */
                ql_gpio_set_level(GPIO_MOTOR_OUT_NUM, LVL_LOW);
                ssd_set_setting(SSD_SETTING_SE);
                settings_save();                
                recompute_secs();
                s.run_time      = (uint16_t)set_time.run_time;
		        s.pause_time    = (uint16_t)set_time.pause_time;
		        s.monitor_time1 = (uint16_t)set_time.mon_time1;
		        s.monitor_time2 = (uint16_t)set_time.mon_time2; 
                mqtt_log_write_and_send(LOG_SETTINGS_EXIT, 0,0, &s);
                ql_rtos_task_sleep_s(3);                
                QL_GPIODEMO_LOG("settings changed and updated to cloud\r\n");
 /*             if(g_state==state_run)
                {
                    ssd_set_setting(SSD_SETTING_SE);
                    ql_gpio_set_level(GPIO_MOTOR_OUT_NUM, LVL_HIGH);
                }
                    
                g_cycle_secs=prev_g_cycle_secs; 
                g_cycle_m1_secs=prev_g_cycle_m1_secs;
                g_cycle_m2_secs=prev_g_cycle_m2_secs; */
                g_mode=Normal;
                g_ble_update_pending=false;
                if(Ignition_flag==true)//use a flag itself as it will go to ignition state and send ign on if previosly off else here you have to again write that code
                {	
            /* 	    if (g_prev_state == state_fault) {
                        g_state = state_fault;
                        ssd_set_setting(g_prev_ssd_state);
                        ESP_LOGI(TAG,"prev_state_fault %d",g_state);
                    } else { */
                        g_state=state_from_setting;
                    
                // }
            }
            else 
            {
                g_mode=Ignition;		
                ssd_set_setting(SSD_SETTING_NONE);
                prev_g_cycle_secs=0; //when ign is off restart the timer from run
                prev_g_cycle_m1_secs=0;
                prev_g_cycle_m2_secs=0;
                    
            }
                break;
            }                
            default:
                break;
        }
    
    }
    QL_GPIODEMO_LOG("demo gpio thread exit");
    ql_rtos_task_delete(NULL);
}

void ql_gpio_app_init(void)
{
    QlOSStatus err = QL_OSI_SUCCESS;
    
    ql_rtos_mutex_create(&settings_mutex);   
    ql_rtos_semaphore_create(&sw_ready_sem, 0);
  //  ql_rtos_task_sleep_s(3);
    /*  g_time.run_time = 1;
    g_time.pause_time = 3;

    settings_save(); */ 
    settings_load();

      
    QL_GPIODEMO_LOG("run=%d pause=%d mon1=%d mon2=%d\r\n",g_time.run_time,g_time.pause_time,g_time.mon_time1,g_time.mon_time2);
    recompute_secs();
    
    err = ql_rtos_task_create(&gpio_task, 4*1024, APP_PRIORITY_NORMAL, "ql_gpiodemo", ql_gpio_demo_thread, NULL, 1);
    if( err != QL_OSI_SUCCESS )
    {
        QL_GPIODEMO_LOG("gpio demo task created failed");
    }
}


