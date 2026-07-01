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

#ifndef MQTT_DEMO_H
#define MQTT_DEMO_H
		
#include "log_manager.h"
#ifdef __cplusplus
		extern "C" {
#endif
		
typedef enum {
    PROV_STATE_IDLE,
    PROV_STATE_WAIT_CERT,       // sent CreateKeysAndCertificate, waiting ACK
    PROV_STATE_WAIT_REGISTER,   // sent RegisterThing, waiting ACK
    PROV_STATE_DONE,            // permanent cert saved, ready to reconnect
    PROV_STATE_FAILED,
} prov_state_t;

bool prov_is_done(void);
void prov_init(void);
void prov_start(void);
bool prov_handle_data(const char *topic, const unsigned char *payload, unsigned short payload_len);
int save_provisioned_creds(const char *cert,const char *key,const char *thing_name);

		/*========================================================================
		 *	function Definition
		 *========================================================================*/
int ql_mqtt_app_init(void);
		
#ifdef __cplusplus
		}/*"C" */
#endif
		
#endif   /*DATACALL_DEMO_H*/

