/**  @file
  spi4_ext_nor_sffs_demo.h

  @brief
  This file is used to define spi4 ext nor sffs demo for different Quectel Project.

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


#ifndef SPI4_EXT_NOR_SFFS_DEMO_H
#define SPI4_EXT_NOR_SFFS_DEMO_H

#include "log_manager.h"
#ifdef __cplusplus
extern "C" {
#endif


/*========================================================================
 *  Variable Definition
 *========================================================================*/
#define SPI4_EXT_NOR_SFFS_DEMO_TASK_PRIO           12
#define SPI4_EXT_NOR_SFFS_DEMO_TASK_STACK_SIZE     4*1024
#define SPI4_EXT_NOR_SFFS_DEMO_TASK_EVENT_CNT      4
#define MAX_RECORDS 4000000
typedef struct
{
    uint32_t write_index;   // Next slot to write
    uint32_t send_index;    // Next slot to send
   // uint32_t record_count;  // Number of valid records (0 to MAX_RECORDS)
} log_metadata_t;

log_metadata_t log_metadata;
void save_metadata(void);
bool read_unsent_data(log_entry_t *log);
/*========================================================================
 *  function Definition
 *========================================================================*/
QlOSStatus ql_spi4_ext_nor_sffs_demo_init(void);
void write_log(log_entry_t *log);


#ifdef __cplusplus
} /*"C" */
#endif

#endif /* SPI4_EXT_NOR_SFFS_DEMO_H */


