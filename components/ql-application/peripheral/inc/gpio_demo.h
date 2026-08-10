/*=================================================================

						EDIT HISTORY FOR MODULE

This section contains comments describing changes made to the module.
Notice that changes are listed in reverse chronological order.

WHEN			  WHO		  WHAT, WHERE, WHY
------------	 -------	 -------------------------------------------------------------------------------

=================================================================*/


#ifndef _GPIODEMO_H
#define _GPIODEMO_H

#include "ql_gpio.h"
#include "log_manager.h"
#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Macro Definition
 ===========================================================================*/
#define ERR_LOW_LEVEL (1<<2)
#define ERR_LS1 (1<<0)
#define ERR_LS2 (1<<1)
#define ERR_ITRIP (1<<3)
#define ERR_MONITOR_TIME (1<<0)

#define FAULT_LS1       (ERR_LS1)
#define FAULT_LS2       (ERR_LS2)
#define FAULT_LL        (ERR_LOW_LEVEL)
#define FAULT_ITRIP     (ERR_ITRIP)
// Combined faults
#define FAULT_LS1_LS2   (ERR_LS1 | ERR_LS2)
#define FAULT_LS1_LL    (ERR_LS1 | ERR_LOW_LEVEL)
#define FAULT_LS1_ITRIP (ERR_LS1 | ERR_ITRIP)
#define FAULT_LS2_LL    (ERR_LS2 | ERR_LOW_LEVEL)
#define FAULT_LS2_ITRIP (ERR_LS2 | ERR_ITRIP)
#define FAULT_LL_ITRIP  (ERR_LOW_LEVEL | ERR_ITRIP)
#define FAULT_LL_LS1_LS2       (ERR_LS1 | ERR_LS2 | ERR_LOW_LEVEL)


/*===========================================================================
 * Struct
 ===========================================================================*/
typedef struct
{
    ql_GpioNum      gpio_num;
    ql_GpioDir      gpio_dir;
    ql_PullMode     gpio_pull;    //for input only
    ql_LvlMode      gpio_lvl;     //for output only
} ql_gpio_cfg;



#define PIN_SW1 (1<<5)
#define PIN_SW2 (1<<9)
#define PIN_SW3 (1<<10)
/*===========================================================================
 * Functions declaration
 ===========================================================================*/
void ql_gpio_app_init(void);
void settings_save(void);
#ifdef __cplusplus
} /*"C" */
#endif

#endif /* _GPIODEMO_H */


