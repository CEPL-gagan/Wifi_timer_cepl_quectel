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

//GPIO NUM define in ql_pin_cfg.h, and the pin function is defined in ql_pin_cfg.c
/*===========================================================================
 * Macro Definition
 ===========================================================================*/
#define QL_GPIODEMO_LOG_LEVEL             QL_LOG_LEVEL_INFO
#define QL_GPIODEMO_LOG(msg, ...)         QL_LOG(QL_GPIODEMO_LOG_LEVEL, "ql_GPIODEMO", msg, ##__VA_ARGS__)
#define QL_GPIODEMO_LOG_PUSH(msg, ...)    QL_LOG_PUSH("ql_GPIODEMO", msg, ##__VA_ARGS__)

typedef enum { Normal, Settings,Ignition,Wireless_Update }  mode_set;
static mode_set g_mode = Ignition;
typedef enum {  state_run, state_pause, state_from_setting, state_fault } state_t;
static state_t g_state = state_run;

static ql_timer_t sec_timer;
static volatile uint32_t g_cycle_secs = 0;

static uint32_t g_run_secs      = 0;
static uint32_t g_pause_secs    = 0;
static uint32_t g_monitor_secs1 = 0;
static uint32_t g_monitor_secs2 = 0;

typedef struct
{
    int32_t run_time;
    int32_t pause_time;
    int32_t mon_time1;
    int32_t mon_time2;
} app_state_t;

static app_state_t g_time =
{
    .run_time   = 3,
    .pause_time = 59,
    .mon_time1  = 0,
    .mon_time2  = 0
};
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

        g_time.run_time   = 3;
        g_time.pause_time = 59;
        g_time.mon_time1  = 0;
        g_time.mon_time2  = 0;
    }
}

void sec_timer_cb(void *ctx)
{
    g_cycle_secs++;
}


/*===========================================================================
 * Variate
 ===========================================================================*/
static ql_gpio_cfg _ql_gpio_cfg[] =
{   /* gpio_num   gpio_dir     gpio_pull    gpio_lvl    */   
    {  GPIO_LOW_LEVEL_NUM,   GPIO_INPUT,   PULL_UP,   0xff     } ,
    {  GPIO_IGN_ON_NUM,   GPIO_INPUT,  0xff,        LVL_HIGH },
    {  GPIO_MOTOR_OUT_NUM,   GPIO_OUTPUT,  0xff,        LVL_HIGH }   
    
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
static void recompute_secs(void)
{
    g_run_secs      = (uint32_t)g_time.run_time      * 60;
    g_pause_secs    = (uint32_t)g_time.pause_time    * 60;
    g_monitor_secs1 = (uint32_t)g_time.mon_time1 * 60;
    g_monitor_secs2 = (uint32_t)g_time.mon_time2 * 60;
}
static void handle_state_run(void)
{
    if (g_cycle_secs >= g_run_secs) {
       QL_GPIODEMO_LOG("pause time started for %d seconds", g_pause_secs);
        g_state = state_pause;     
        ql_gpio_set_level(GPIO_MOTOR_OUT_NUM, LVL_LOW);
        g_cycle_secs = 0;    
    }

}
static void handle_state_pause(void)
{
    if (g_cycle_secs >= g_pause_secs) {
        QL_GPIODEMO_LOG("run time started for %d seconds", g_run_secs);
        g_state         = state_run;
        ql_gpio_set_level(GPIO_MOTOR_OUT_NUM, LVL_HIGH);
        g_cycle_secs = 0;       
        return;//if manual is pressed at end it will remain in pause state, so return here 
    }
}
static void ql_gpio_demo_thread(void *param)
{
    QL_GPIODEMO_LOG("gpio demo thread enter, param 0x%x", param);

    ql_event_t event;
 //   ql_timer_t sec_timer;

    
   // uint8_t change_flg = 0;
    uint16_t num;

    ql_GpioDir  gpio_dir;
    ql_PullMode gpio_pull;
    ql_LvlMode  gpio_lvl;

    ql_pin_set_func(PIN_MOTOR_OUT, 4);  
    ql_pin_set_func(PIN_LOW_LEVEL, 5);
    ql_pin_set_func(PIN_IGN_ON, 0);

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
            ql_gpio_set_direction(_ql_gpio_cfg[num].gpio_num, GPIO_INPUT);
            ql_gpio_set_level(_ql_gpio_cfg[num].gpio_num, PULL_UP?LVL_HIGH:LVL_LOW);
        }
        else
        {
            ql_gpio_set_direction(_ql_gpio_cfg[num].gpio_num, GPIO_OUTPUT);
            ql_gpio_set_level(_ql_gpio_cfg[num].gpio_num, LVL_LOW);
        }
    }
    QL_GPIODEMO_LOG("gpio time %d", g_cycle_secs);
    ql_rtos_task_sleep_s(3);
    QL_GPIODEMO_LOG("gpio time %d", g_cycle_secs);

    while(1)
    {
        ql_event_wait(&event, 1);

        switch(g_mode)
        {
            case Normal:
            {
                ql_gpio_get_level(GPIO_IGN_ON_NUM, &gpio_lvl);
                if(gpio_lvl == LVL_HIGH)
                {
                    QL_GPIODEMO_LOG("IGNITION OFF");
                    ql_gpio_set_level(GPIO_MOTOR_OUT_NUM, LVL_LOW);
                    g_mode = Ignition;
                    break;
                }
                switch (g_state)
                {                 
                    case state_run:   handle_state_run();        break;
                    case state_pause: handle_state_pause();      break;
                    case state_fault:       break;// handle_state_fault(); break;
                    case state_from_setting:break;// handle_setting_to_normal(); break;
                }
                break;
            }
                 
            case Settings:
            {
                break;
            }                
            case Ignition:
            {
               ql_gpio_get_level(GPIO_IGN_ON_NUM, &gpio_lvl);
               if(gpio_lvl == LVL_LOW)
               {
                   QL_GPIODEMO_LOG("IGNITION ON");
                   g_mode = Normal;
                   g_state = state_run;
                   g_cycle_secs = 0;
                   ql_gpio_set_level(GPIO_MOTOR_OUT_NUM, LVL_HIGH);
                   
               }
               break;
            }
                
            case Wireless_Update:
            {
                break;
            }                
            default:
                break;
        }


      //  gpio_dir  = GPIO_OUTPUT;
     //   gpio_lvl  = LVL_LOW;
       // ql_gpio_set_direction(_ql_gpio_cfg[0].gpio_num, gpio_dir);
      //  ql_gpio_set_level(GPIO_MOTOR_OUT_NUM, LVL_LOW);
    //    ql_rtos_task_sleep_s(1);
     //   gpio_dir  = GPIO_OUTPUT;
    //    gpio_lvl  = LVL_HIGH;
      //  ql_gpio_set_direction(_ql_gpio_cfg[0].gpio_num, gpio_dir);
       // ql_gpio_set_level(GPIO_MOTOR_OUT_NUM, LVL_HIGH);
     //   ql_rtos_task_sleep_s(1);

    
    }
    QL_GPIODEMO_LOG("gagan........................................................");
    ql_rtos_task_delete(NULL);
}

void ql_gpio_app_init(void)
{
    QlOSStatus err = QL_OSI_SUCCESS;
    ql_task_t gpio_task = NULL;
    init_timer(gpio_task);
/*     g_time.run_time = 1;
    g_time.pause_time = 3;

    settings_save(); */
    settings_load();

QL_GPIODEMO_LOG("run=%d pause=%d mon1=%d mon2=%d\r\n",
       g_time.run_time,
       g_time.pause_time,
       g_time.mon_time1,
       g_time.mon_time2);
    recompute_secs();
    
    err = ql_rtos_task_create(&gpio_task, 1024, APP_PRIORITY_NORMAL, "ql_gpiodemo", ql_gpio_demo_thread, NULL, 1);
    if( err != QL_OSI_SUCCESS )
    {
        QL_GPIODEMO_LOG("gpio demo task created failed");
    }
}


