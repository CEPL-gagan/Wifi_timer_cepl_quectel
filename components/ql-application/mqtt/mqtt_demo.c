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



#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "ql_api_osi.h"
#include "ql_api_nw.h"

#include "ql_log.h"
#include "ql_api_datacall.h"
#include "ql_mqttclient.h"
#include "mqtt_demo.h"
#include "ql_ssl.h"
#include "cJSON.h"
#include "I2C_demo.h"
#include "spi4_ext_nor_sffs_demo.h"

#define QL_MQTT_LOG_LEVEL	            QL_LOG_LEVEL_INFO
#define QL_MQTT_LOG(msg, ...)			QL_LOG(QL_MQTT_LOG_LEVEL, "ql_MQTT", msg, ##__VA_ARGS__)
#define QL_MQTT_LOG_PUSH(msg, ...)	    QL_LOG_PUSH("ql_MQTT", msg, ##__VA_ARGS__)
static ql_task_t mqtt_task = NULL;
static ql_task_t mqtt_task_send = NULL;

#define MQTT_CLIENT_IDENTITY        "quectel_01"
#define MQTT_CLIENT_USER            ""
#define MQTT_CLIENT_PASS            ""

// ── NVS keys ──────────────────────────────────────────────────────────────────
#define NVS_NAMESPACE        "fleet_prov"
#define NVS_KEY_DONE         "done"          // u8  — 1 = provisioned
#define NVS_KEY_CERT         "perm_cert"     // blob
#define NVS_KEY_KEY          "perm_key"      // blob
#define NVS_KEY_THING        "thing_name"    // str

// ── AWS Fleet Provisioning reserved topics ────────────────────────────────────
//#define PROV_TEMPLATE_NAME         "YourTemplateName"   // ← change this

#define TOPIC_CREATE_KEYS          "$aws/certificates/create/json"
#define TOPIC_CREATE_KEYS_ACCEPTED "$aws/certificates/create/json/accepted"
#define TOPIC_CREATE_KEYS_REJECTED "$aws/certificates/create/json/rejected"

#define TOPIC_REGISTER_FMT         "$aws/provisioning-templates/%s/provision/json"
#define TOPIC_REGISTER_ACCEPT_FMT  "$aws/provisioning-templates/%s/provision/json/accepted"
#define TOPIC_REGISTER_REJECT_FMT  "$aws/provisioning-templates/%s/provision/json/rejected"

#define PROV_TEMPLATE_NAME   "ST_Timer_Fleet_Template_NO_SER" 
#define MAX_CERT_SIZE 4096
#define MQTT_TOPIC_MAX_LEN 256
// ── Module state ──────────────────────────────────────────────────────────────
static volatile prov_state_t g_state = PROV_STATE_IDLE;
int8_t ram_done=-1;
static char *g_new_cert         = NULL;   // certificatePem  (~1.2 KB)
static char *g_new_key          = NULL;   // privateKey      (~1.7 KB)
static char  g_ownership_token[512] = {0};
static char  g_cert_id[128]     = {0};

#define USE_CRT_BUFFER 1

#define MQTT_CLIENT_QUECTEL_URL                  "mqtts://a2m8ky56zyffbc-ats.iot.ap-south-1.amazonaws.com"
#define MQTT_CLIENT_ONENET_URL                   "mqtt://mqtts.heclouds.com:1883" //onenet 的ip地址

#if USE_CRT_BUFFER
#define MQTT_CLIENT_QUECTEL_SSL_URL              "mqtts://a2m8ky56zyffbc-ats.iot.ap-south-1.amazonaws.com"
#else
#define MQTT_CLIENT_QUECTEL_SSL_URL              "mqtts://220.180.239.212:8307"
#endif
#define MQTT_CLIENT_ONENET_SSL_URL               "mqtts://mqttstls.heclouds.com:8883"//onenet 的ip地址

// publist 的内容
#define MQTT_PUB_MSG0 "{\"id\": 000000,\"dp\": {\"temperatrue\": [{\"v\": 0.001,}],\"power\": [{\"v\": 0.001,}]}}"
#define MQTT_PUB_MSG1 "{\"id\": 111111,\"dp\": {\"temperatrue\": [{\"v\": 1.000,}],\"power\": [{\"v\": 1.001,}]}}"
#define MQTT_PUB_MSG2 "{\"id\": 222222,\"dp\": {\"temperatrue\": [{\"v\": 2.000,}],\"power\": [{\"v\": 2.002,}]}}"

static ql_sem_t  mqtt_semp;
mqtt_client_t  mqtt_cli;
static volatile bool  mqtt_connected = 0;
static volatile bool g_flush_running    = false;
static volatile bool g_mqtt_initialized = false;

static char *g_perm_cert     = NULL;
static char *g_perm_key      = NULL;
int g_perm_cert_len = 0;
int g_perm_key_len  = 0;
static char g_thing_name[128] = {0};   // filled on RegisterThing/accepted

prov_state_t prov_get_state(void) { return g_state; }

struct mqtt_connect_client_info_t  client_info = {0};
int is_user_onenet = 0;
uint16_t sim_cid;
char g_ble_name[32] = "DEVICE_TEST";
log_entry_t e;
extern double sender_lat;
extern double sender_lon;
#if USE_CRT_BUFFER
char *root_ca_crt_buffer="-----BEGIN CERTIFICATE-----\r\n\
MIIDQTCCAimgAwIBAgITBmyfz5m/jAo54vB4ikPmljZbyjANBgkqhkiG9w0BAQsF\r\n\
ADA5MQswCQYDVQQGEwJVUzEPMA0GA1UEChMGQW1hem9uMRkwFwYDVQQDExBBbWF6\r\n\
b24gUm9vdCBDQSAxMB4XDTE1MDUyNjAwMDAwMFoXDTM4MDExNzAwMDAwMFowOTEL\r\n\
MAkGA1UEBhMCVVMxDzANBgNVBAoTBkFtYXpvbjEZMBcGA1UEAxMQQW1hem9uIFJv\r\n\
b3QgQ0EgMTCCASIwDQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBALJ4gHHKeNXj\r\n\
ca9HgFB0fW7Y14h29Jlo91ghYPl0hAEvrAIthtOgQ3pOsqTQNroBvo3bSMgHFzZM\r\n\
9O6II8c+6zf1tRn4SWiw3te5djgdYZ6k/oI2peVKVuRF4fn9tBb6dNqcmzU5L/qw\r\n\
IFAGbHrQgLKm+a/sRxmPUDgH3KKHOVj4utWp+UhnMJbulHheb4mjUcAwhmahRWa6\r\n\
VOujw5H5SNz/0egwLX0tdHA114gk957EWW67c4cX8jJGKLhD+rcdqsq08p8kDi1L\r\n\
93FcXmn/6pUCyziKrlA4b9v7LWIbxcceVOF34GfID5yHI9Y/QCB/IIDEgEw+OyQm\r\n\
jgSubJrIqg0CAwEAAaNCMEAwDwYDVR0TAQH/BAUwAwEB/zAOBgNVHQ8BAf8EBAMC\r\n\
AYYwHQYDVR0OBBYEFIQYzIU07LwMlJQuCFmcx7IQTgoIMA0GCSqGSIb3DQEBCwUA\r\n\
A4IBAQCY8jdaQZChGsV2USggNiMOruYou6r4lK5IpDB/G/wkjUu0yKGX9rbxenDI\r\n\
U5PMCCjjmCXPI6T53iHTfIUJrU6adTrCC2qJeHZERxhlbI1Bjjt/msv0tadQ1wUs\r\n\
N+gDS63pYaACbvXy8MWy7Vu33PqUXHeeE6V/Uq2V8viTO96LXFvKWlJbYK8U90vv\r\n\
o/ufQJVtMVT8QtPHRh8jrdkPSHCa2XV4cdFyQzR1bldZwgJcJmApzyMZFo6IQ6XU\r\n\
5MsI+yMRQ+hDKXJioaldXgjUkK642M4UwtBV8ob2xJNDd2ZhwLnoQdeXeGADbkpy\r\n\
rqXRfboQnoZsG4q5WTP468SQvvG5\r\n\
-----END CERTIFICATE-----";

char *client_crt_buffer= "-----BEGIN CERTIFICATE-----\r\n\
MIIDWTCCAkGgAwIBAgIUdJnzJi612z4CD9DWJUM1mOvhZQowDQYJKoZIhvcNAQEL\r\n\
BQAwTTFLMEkGA1UECwxCQW1hem9uIFdlYiBTZXJ2aWNlcyBPPUFtYXpvbi5jb20g\r\n\
SW5jLiBMPVNlYXR0bGUgU1Q9V2FzaGluZ3RvbiBDPVVTMB4XDTI2MDYwMTExMDA0\r\n\
MVoXDTQ5MTIzMTIzNTk1OVowHjEcMBoGA1UEAwwTQVdTIElvVCBDZXJ0aWZpY2F0\r\n\
ZTCCASIwDQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBALPFEyP1+5dxfBU1uwuw\r\n\
6VOl8+D7tNv4vuWGwe3xFr0jtnLBsFJ1yHQO2hLLhh++1ELY5uDHIEnCqfQwZwu0\r\n\
6iUKu0kTfRXN7De6KngUw4iagiIKud9LkiPc8JTbNP4FKxw+hqW5WJ+MjukhJXDq\r\n\
8ZrmWhy64bVsW1HXDOBWJJd0ddWPEwnbz060NTzEPfxeL6Z03zxtcaarGAMhzRmC\r\n\
BGGhjJIn4Ey5uQbLCI695ebly92G2KtuYjqlfi/GYul2WRIAQUrge+DUD7wqVlPE\r\n\
KlAiBM3HqSjdzBe778MrqN18ks+VpqhhoL3fECNDxmhXciIGVd3HflRgzx7ddXp9\r\n\
ICMCAwEAAaNgMF4wHwYDVR0jBBgwFoAUvOCRlfJXzbuxfyBzWP2EJGV5reQwHQYD\r\n\
VR0OBBYEFAx4RxStywGLSkSyH+uGTUN66RkBMAwGA1UdEwEB/wQCMAAwDgYDVR0P\r\n\
AQH/BAQDAgeAMA0GCSqGSIb3DQEBCwUAA4IBAQCRK9HN5Gh3zvbLWzVAFr3Uu0dR\r\n\
YUaN4LKaJwMbECbXPh7pcY3zB1Ua6clUQyzKbprUjagF7nHJiYgx/pZh0aUVXjEP\r\n\
h8/UuNl1WEF7kdpOWG5GYanhO+66paQu5PyBoljM2Ka3YJXVDeos/7l5gG+RYX9D\r\n\
i4L6p0Tz2vNYbjFKgxH6qNQsu5HgmCWjnOJpbAW3JDDJe3yg8mgh4WlgsM14tvxp\r\n\
fDOlJuDDXlsjQNrWh63L5SEfBt7yCuaQRn3Kkrl1l5xJf3kWhzwsCkzFpawWTr/l\r\n\
hKC6SBvAvrAK2EHw2wl1eRoiBTum5Gyr3w37OumT7MJPZ0wAw8JVeWCYQWlX\r\n\
-----END CERTIFICATE-----";

char *client_key_buffer= "-----BEGIN RSA PRIVATE KEY-----\r\n\
MIIEowIBAAKCAQEAs8UTI/X7l3F8FTW7C7DpU6Xz4Pu02/i+5YbB7fEWvSO2csGw\r\n\
UnXIdA7aEsuGH77UQtjm4McgScKp9DBnC7TqJQq7SRN9Fc3sN7oqeBTDiJqCIgq5\r\n\
30uSI9zwlNs0/gUrHD6GpblYn4yO6SElcOrxmuZaHLrhtWxbUdcM4FYkl3R11Y8T\r\n\
CdvPTrQ1PMQ9/F4vpnTfPG1xpqsYAyHNGYIEYaGMkifgTLm5BssIjr3l5uXL3YbY\r\n\
q25iOqV+L8Zi6XZZEgBBSuB74NQPvCpWU8QqUCIEzcepKN3MF7vvwyuo3XySz5Wm\r\n\
qGGgvd8QI0PGaFdyIgZV3cd+VGDPHt11en0gIwIDAQABAoIBAFNio3k3vUbHBhZU\r\n\
gPlwSxpYzOHb/01VeT7AHi4/eRuseBGM1Du7lIp45SB4tTL+cji7oYQ7+Tcdi3XQ\r\n\
Ccw9U6pw6uR/nLLDfMFwoghnITe464nczdDMnfHypsl1UIRPY2rLeetfKMOBED0E\r\n\
+fgBkqYWGVBgQxfDNiylAr0AWCLDw1BdPuVdHcNCy/aKrZym9URfpZjwOdydAjzT\r\n\
IKLi7eur/SYVfYh7lSaD4A3MS0vheW1ZDfoKl7UaLOInEb8rLVetzDwaiCnWQsMY\r\n\
mgKswhc4OawpDf6BGAcM1VwfaIX8Pb1Csc0GPpn352U2njxQsvrSZXZmE8M47B5H\r\n\
uA6dEskCgYEA7mkkaFpsTvBMP/exumFrKae2iNaIu0SOobx81faKDg5Aba2Eaj82\r\n\
IzX7MNJr7P33oJx4MYQlnLpajkBuGFeEWNRfTrkCu2pPg6YaR/8kU+UWMW75vCkv\r\n\
Ddv1p/PdgK9kkjitMbdrbvKGzY9jsSmKLBRwZZhSjStiQxw4rzbUDZcCgYEAwQhi\r\n\
JoysFVsTL+VxVkMVtACSWD7rxWzS/t8PGHOFtAcmd7ZXUZayTSn+WVNng2WtbFXt\r\n\
/gbu4mONPQ4B4YDrA+40uctEmWj/egtwu2DNteUpRqWLvcJBtSmaO8as5l9aIyei\r\n\
I1/nZsEXfRI6lU8dUN6+O3NDqLejMICgy/id61UCgYEAjqvHCNfL5vVwe/tLlYDE\r\n\
83mVB5By5LZjMLCueBCAj2bB8aCcFETdrfaY6p+RzJIzBR994gv1wjPXCzfNaq28\r\n\
2rfEjUS0ONmm2d6l7Z3m7Hm0bUK/GnX+3ala+fY7AM51PffC1XSxSwTB3PPJMfTs\r\n\
5fIZTQL5q9dhh021Mk16WuMCgYARs60cj+XwB2wZBleAa6J/4VWKVirU7gfja508\r\n\
xstKGSXD8KrNRp6PSPyUQHvLpvVia/bpRsV9aVe4c6JkhagHsj6Pkz51OxXCoW3z\r\n\
IQt8VMmWOvQ3sKrJ7EjClpOghLoFY0sRJ2hXGfoHdDZ/HsQ3eFXFqepYfI6wkfss\r\n\
+V2yCQKBgFDdqbqhn7YiLa7E3unP6to6Xnw19tt0a6GTir6i8JzAgcjWxCMfSvYO\r\n\
IuXd6YwKdSznlaiMt5ld++fruZ3Y+iFDBGT2CxOmt4S29kXvXeeHaUh9347DOulG\r\n\
zP0TklEu6uiei3gady4AyXPMw+wwToXFm8MjWkBlv61TELVZZmDU\r\n\
-----END RSA PRIVATE KEY-----";
#endif

static void mqtt_state_exception_cb(mqtt_client_t *client)
{
	QL_MQTT_LOG("mqtt session abnormal disconnect");
	mqtt_connected = 0;
	g_mqtt_initialized=0;
}

static void mqtt_connect_result_cb(mqtt_client_t *client, void *arg, mqtt_connection_status_e status)
{
	QL_MQTT_LOG("status: %d", status);
	
	if(status == 0){
		mqtt_connected = 1;
	}
/* 	if (!prov_is_done()) {
	    // ── First boot: claim cert session — run provisioning ──
	    QL_MQTT_LOG( "Claim cert connected — starting provisioning");
	    prov_start();

	} else {
	    // ── Normal operation: flush unsent log entries ──
	    QL_MQTT_LOG( "Permanent cert connected — flushing logs");
	   
	  //  xTaskCreatePinnedToCore(mqtt_flush_task, "mqtt_flush",8192, NULL, 5, NULL, 0);
	}	 */
	ql_rtos_semaphore_release(mqtt_semp);
}

static void mqtt_requst_result_cb(mqtt_client_t *client, void *arg,int err)
{
	QL_MQTT_LOG("err mqtt_requst_result_cb: %d", err);
	ql_rtos_semaphore_release(mqtt_semp);
}

static void mqtt_inpub_data_cb(mqtt_client_t *client, void *arg, int pkt_id, const char *topic, const unsigned char *payload, unsigned short payload_len)
{
 	if (!prov_is_done()) {
	    if (prov_handle_data(topic, payload, payload_len)) 
		{

	        // Check if provisioning just completed this call
			
/* 	        if (prov_get_state() == PROV_STATE_DONE) {
	            QL_MQTT_LOG( "Provisioning done — reinitializing with permanent cert");

	            // Small delay — let AWS finish its internal state
				ql_rtos_task_sleep_s(1);
			//	ql_mqtt_client_deinit(&mqtt_cli);
	            // Tear down claim cert client completely
				ql_mqtt_client_deinit(&mqtt_cli);
	           // mqtt_cli      = NULL;
				
	            mqtt_connected   = false;
	            g_mqtt_initialized = false;

	            // mqtt_manager_init() will now load permanent cert from NVS
	         //   mqtt_manager_init();
	        }
	        else if (prov_get_state() == PROV_STATE_FAILED) {
	            QL_MQTT_LOG( "Provisioning failed — will retry on next boot");
	            // Device stays connected with claim cert but can't publish logs
	            // Watchdog / reboot timer would trigger retry
	        } */
	    }
	}
	else
	{
	/* 	cJSON* root=cJSON_Parse((const char*)payload);
		cJSON* name=cJSON_GetObjectItem(root,"deviceName");
		cJSON* r=cJSON_GetObjectItem(root,"runTime");
		cJSON* p=cJSON_GetObjectItem(root,"pauseTime");
		cJSON* m1=cJSON_GetObjectItem(root,"monitorTime1");
		cJSON* m2=cJSON_GetObjectItem(root,"monitorTime2");
		cJSON* g=cJSON_GetObjectItem(root,"greaseParameter");
		//strcpy(g_ble_name,strdup(name->valuestring));
		strncpy(g_ble_name, name->valuestring, sizeof(g_ble_name) - 1);
		g_ble_name[sizeof(g_ble_name) - 1] = '\0';
		int ret;		
        ret = ql_nvm_fwrite("ble",g_ble_name,sizeof(g_ble_name),1);
	    if(ret<=0)
        {
            QL_MQTT_LOG("error saving ble name");
        } 
		settings_update((uint16_t)r->valuedouble,(uint16_t)p->valuedouble,(uint16_t)m1->valuedouble,(uint16_t)m2->valuedouble,(uint16_t)g->valuedouble);


		cJSON_Delete(root); */
		cJSON *root = cJSON_Parse((const char *)payload);
		if (root == NULL)
		{
			QL_MQTT_LOG("Invalid JSON");
			return;
		}

		/* deviceName */
		cJSON *name = cJSON_GetObjectItem(root, "deviceName");
		if (cJSON_IsString(name) && name->valuestring != NULL && strlen(name->valuestring) > 0)
		{
			strncpy(g_ble_name, name->valuestring, sizeof(g_ble_name) - 1);
			g_ble_name[sizeof(g_ble_name) - 1] = '\0';

			int ret = ql_nvm_fwrite("ble", g_ble_name, sizeof(g_ble_name), 1);
			if (ret < 0)
			{
				QL_MQTT_LOG("Failed to save BLE name");
			}
		}
		else
		{
			QL_MQTT_LOG("deviceName not present or empty");
		}

		/* Numeric parameters */
		cJSON *r  = cJSON_GetObjectItem(root, "runTime");
		cJSON *p  = cJSON_GetObjectItem(root, "pauseTime");
		cJSON *m1 = cJSON_GetObjectItem(root, "monitorTime1");
		cJSON *m2 = cJSON_GetObjectItem(root, "monitorTime2");
		cJSON *g  = cJSON_GetObjectItem(root, "greaseParameter");

		if (cJSON_IsNumber(r) && cJSON_IsNumber(p) && cJSON_IsNumber(m1) && cJSON_IsNumber(m2) && cJSON_IsNumber(g))
		{
			settings_update((uint16_t)r->valueint,(uint16_t)p->valueint,(uint16_t)m1->valueint,(uint16_t)m2->valueint,(uint16_t)g->valueint);
		}
		else
		{
			QL_MQTT_LOG("One or more settings are missing or invalid");
		}

		cJSON_Delete(root);

	} 
	QL_MQTT_LOG("topic: %s", topic);
	QL_MQTT_LOG("payload: %s", payload);
	QL_MQTT_LOG("payload len ..sfhk: %d", payload_len);
}

static void mqtt_disconnect_result_cb(mqtt_client_t *client, void *arg,int err){
	QL_MQTT_LOG("err: %d", err);
	
	ql_rtos_semaphore_release(mqtt_semp);
}
static void prov_free_intermediates(void)
{
    free(g_new_cert);   g_new_cert = NULL;
    free(g_new_key);    g_new_key  = NULL;
    memset(g_ownership_token, 0, sizeof(g_ownership_token));
    memset(g_cert_id,         0, sizeof(g_cert_id));
}
static void send_register_thing()
{
    char reg_topic[128], reg_accept[128], reg_reject[128];
    snprintf(reg_topic,  sizeof(reg_topic),  TOPIC_REGISTER_FMT,        PROV_TEMPLATE_NAME);
    snprintf(reg_accept, sizeof(reg_accept), TOPIC_REGISTER_ACCEPT_FMT, PROV_TEMPLATE_NAME);
    snprintf(reg_reject, sizeof(reg_reject), TOPIC_REGISTER_REJECT_FMT, PROV_TEMPLATE_NAME);

	if(ql_mqtt_sub_unsub(&mqtt_cli, reg_accept, 1, mqtt_requst_result_cb,NULL, 1) == MQTTCLIENT_WOUNDBLOCK)
	{
		QL_MQTT_LOG("wait subscrible reg_accept result1");
    	ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);
    }
	if(ql_mqtt_sub_unsub(&mqtt_cli, reg_reject, 1, mqtt_requst_result_cb,NULL, 1) == MQTTCLIENT_WOUNDBLOCK)
	{
		QL_MQTT_LOG("wait subscrible result1");
    	ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);
    }	
	//ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);

    // ── Match Python exactly: parameters is empty {} ──────────────────────────
    cJSON *root   = cJSON_CreateObject();
    cJSON *params = cJSON_CreateObject();   // empty — no SerialNumber
    cJSON_AddStringToObject(root, "certificateOwnershipToken", g_ownership_token);
    cJSON_AddItemToObject(root, "parameters", params);

    char *payload = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);

	if(ql_mqtt_publish(&mqtt_cli, reg_topic, payload, strlen(payload), 1, 0, mqtt_requst_result_cb,NULL) == MQTTCLIENT_WOUNDBLOCK)//after this goes to callback - mqtt_requst_result_cb then mqtt_inpub_data_cb where we get thing name 
	{
    	QL_MQTT_LOG("wait publish result1");
    	ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);
    }
	ql_rtos_task_sleep_s(2);
    free(payload);
    g_state = PROV_STATE_WAIT_REGISTER;
    QL_MQTT_LOG( "Sent RegisterThing — no parameters (msg_id)");
}

bool start_reg=false;
// ── MQTT_EVENT_DATA dispatcher ────────────────────────────────────────────────
bool prov_handle_data(const char *topic, const unsigned char *payload, unsigned short payload_len)
{
    if (g_state != PROV_STATE_WAIT_CERT &&
        g_state != PROV_STATE_WAIT_REGISTER) return false;

    // Build null-terminated topic string
/*     char topic[256] = {0};
    size_t tlen = (event->topic_len < sizeof(topic) - 1)
                        ? event->topic_len : sizeof(topic) - 1;
    memcpy(topic, event->topic, tlen); */
/* 	
	size_t tlen = (strlen(topic)+1);
	topic[tlen]='\0'; */

    // Build null-terminated data string
    char *data = malloc(payload_len + 1);
    if (!data) return true;  // consumed but failed
    memcpy(data, payload, payload_len);
    data[payload_len] = '\0';

    bool consumed = true;   // assume we handle it

    // ── CreateKeysAndCertificate/accepted ─────────────────────────────────────
    if (strcmp(topic, TOPIC_CREATE_KEYS_ACCEPTED) == 0)
    {
        QL_MQTT_LOG( "CreateCert accepted — parsing cert + key");

        cJSON *root = cJSON_Parse(data);
        if (!root) {
            QL_MQTT_LOG( "Failed to parse CreateCert response");
            g_state = PROV_STATE_FAILED;
            goto done;
        }

        cJSON *cert_item  = cJSON_GetObjectItem(root, "certificatePem");
        cJSON *key_item   = cJSON_GetObjectItem(root, "privateKey");
        cJSON *token_item = cJSON_GetObjectItem(root, "certificateOwnershipToken");
        cJSON *id_item    = cJSON_GetObjectItem(root, "certificateId");

        if (!cert_item || !key_item || !token_item || !id_item) {
            QL_MQTT_LOG( "Missing fields in CreateCert response");
            cJSON_Delete(root);
            g_state = PROV_STATE_FAILED;
            goto done;
        }

        // Heap-allocate — these survive until DONE or FAILED
        // AWS returns \n as literal \n in JSON — cJSON unescapes this correctly
        g_new_cert = strdup(cert_item->valuestring);
        g_new_key  = strdup(key_item->valuestring);
        QL_MQTT_LOG( "CERT RECEIVED:\n%.120s", g_new_cert);
	   	QL_MQTT_LOG( "KEY RECEIVED:\n%.120s", g_new_key);
        strlcpy(g_ownership_token, token_item->valuestring, sizeof(g_ownership_token));
        strlcpy(g_cert_id,         id_item->valuestring,    sizeof(g_cert_id));
        cJSON_Delete(root);

        if (!g_new_cert || !g_new_key) {
            QL_MQTT_LOG( "Out of memory saving cert/key");
            prov_free_intermediates();
            g_state = PROV_STATE_FAILED;
            goto done;
        }

        QL_MQTT_LOG( "Got cert (id=%.16s...) — sending RegisterThing", g_cert_id);

		//QlOSStatus ret = ql_rtos_event_group_set(g_prov_event,(1 << 0),&current_bits);
		start_reg=true;
        //send_register_thing();
    }

    // ── CreateKeysAndCertificate/rejected ─────────────────────────────────────
    else if (strcmp(topic, TOPIC_CREATE_KEYS_REJECTED) == 0)
    {
        QL_MQTT_LOG( "CreateCert REJECTED by AWS: %s", data);
        // AWS rejected: statusCode + errorCode + errorMessage in payload
        g_state = PROV_STATE_FAILED;
    }

	// ── In prov_handle_data() — RegisterThing/accepted block ─────────────────────
	else if (strstr(topic, "provision/json/accepted"))
	{
	    cJSON *root = cJSON_Parse(data);
	    const char *thing_name = "unknown";
	
	    if (root) {
	        cJSON *tn = cJSON_GetObjectItem(root, "thingName");
	        if (tn && tn->valuestring) {
	            thing_name = tn->valuestring;
	            strlcpy(g_thing_name, thing_name, sizeof(g_thing_name));  // ← save to RAM
	        }
	    }
	
	    QL_MQTT_LOG( "RegisterThing accepted — thingName: %s", thing_name);
		int err= save_provisioned_creds(g_new_cert,g_new_key,thing_name);
	
	    if (root) cJSON_Delete(root);

        if (err <= 0) {
            QL_MQTT_LOG( "NVS save failed — will retry on next boot");
            g_state = PROV_STATE_FAILED;
            goto done;
        }

        QL_MQTT_LOG( "Provisioning complete — permanent cert saved to NVS");
        prov_free_intermediates();   // free ~3 KB of RAM
        g_state = PROV_STATE_DONE;
    }

    // ── RegisterThing/rejected ────────────────────────────────────────────────
    else if (strstr(topic, "provision/json/rejected"))
    {
        QL_MQTT_LOG( "RegisterThing REJECTED by AWS: %s", data);
        // Don't save done flag — next boot retries from scratch
        // Don't save cert either — it was never associated with a Thing
        prov_free_intermediates();
        g_state = PROV_STATE_FAILED;
    }

    else {
        consumed = false;   // not a provisioning topic
    }

done:
    free(data);
    return consumed;
}
int save_provisioned_creds(const char *cert,const char *key,const char *thing_name)//
{
    int ret;
     ret = ql_nvm_fwrite("device_cert.pem",(void *)cert,strlen(cert) + 1,1);
    if(ret <= 0)
        goto cleanup;
    ret = ql_nvm_fwrite("device_key.pem",(void *)key,strlen(key) + 1,1);
    if(ret <= 0)
        goto cleanup;	
    ret = ql_nvm_fwrite("thing_name.txt",(void *)thing_name,strlen(thing_name) + 1,1);
    if(ret <= 0)
        goto cleanup;
    /* Mark provisioning complete LAST */
    uint8_t done = 1;
    ret = ql_nvm_fwrite("prov_done",&done,sizeof(done),1);
	if(ret<=0)
    	goto cleanup;
	else
		ram_done=1;
cleanup:
	QL_MQTT_LOG("error to write certs: %d", ret);
	return ret;
}


const char *prov_get_thing_name(void)
{
    if (g_thing_name[0] != '\0') return g_thing_name;   //no need to read if stored in ram
	int ret;
	ret = ql_nvm_fread("thing_name.txt",(void *)g_thing_name,sizeof(g_thing_name),1);  
	if(ret<=0)
	{
		QL_MQTT_LOG("NO THING NAME FOUND " );
		return NULL; 
	}
		 
 	g_thing_name[sizeof(g_thing_name) - 1] = '\0';
	QL_MQTT_LOG("g_thing_name: %s", g_thing_name);
    return g_thing_name;
}


int prov_load_permanent_cert(char **cert_out, char **key_out)  // remove the len params — they're never used by caller
{
    int cert_len = 0, key_len = 0;

    *cert_out = NULL;   // always initialize outputs
    *key_out  = NULL;

    // +1 for null terminator
    *cert_out = malloc(MAX_CERT_SIZE + 1);
    if (!*cert_out) {
        QL_MQTT_LOG("OOM allocating cert buffer");
        return -1;
    }

    cert_len = ql_nvm_fread("device_cert.pem", *cert_out, MAX_CERT_SIZE, 1);
    if (cert_len <= 0) {
        QL_MQTT_LOG("Failed to read cert: %d", cert_len);
        goto cleanup;
    }
    (*cert_out)[cert_len] = '\0';   // ← null terminate
    QL_MQTT_LOG("cert len %d", cert_len);

    *key_out = malloc(MAX_CERT_SIZE + 1);
    if (!*key_out) {
        QL_MQTT_LOG("OOM allocating key buffer");
        goto cleanup;
    }

    key_len = ql_nvm_fread("device_key.pem", *key_out, MAX_CERT_SIZE, 1);
    if (key_len <= 0) {
        QL_MQTT_LOG("Failed to read key: %d", key_len);
        goto cleanup;
    }
    (*key_out)[key_len] = '\0';     // ← null terminate
    QL_MQTT_LOG("key len %d", key_len);

    return key_len;   // or return cert_len, or return 0 for success — pick one convention

cleanup:
    QL_MQTT_LOG("error reading certs: cert_len=%d key_len=%d", cert_len, key_len);
    free(*cert_out);  *cert_out = NULL;
    free(*key_out);   *key_out  = NULL;
    return -1;
}
// ── NVS helpers ───────────────────────────────────────────────────────────────
bool prov_is_done(void)//use ram to stor result in variable
{
    uint8_t done = 0;
	if(ram_done != -1) return ram_done;
	int ret;
	ret = ql_nvm_fread("prov_done",(void *)&done,sizeof(done),1);  
	if(ret<=0)
	{
		QL_MQTT_LOG("prov_is_done error reading: %d", done);
		return 0; 
	}
		
	ram_done=done; 
	QL_MQTT_LOG("prov_is_done: %d", done);
	return done;
}
void prov_init(void)
{
    g_state = PROV_STATE_IDLE;
    // NVS must already be initialized by app_main before calling this
}
void prov_start()
{
    if (g_state != PROV_STATE_IDLE) {
        QL_MQTT_LOG( "prov_start called in state %d — ignored", g_state);
        return;
    }

    QL_MQTT_LOG( "Starting fleet provisioning — subscribing to cert topics");

	if(ql_mqtt_sub_unsub(&mqtt_cli, TOPIC_CREATE_KEYS_ACCEPTED, 1, mqtt_requst_result_cb,NULL, 1) == MQTTCLIENT_WOUNDBLOCK)
	{
		QL_MQTT_LOG("wait subscrible result1");
    	ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);
    }
	if(ql_mqtt_sub_unsub(&mqtt_cli, TOPIC_CREATE_KEYS_REJECTED, 1, mqtt_requst_result_cb,NULL, 1) == MQTTCLIENT_WOUNDBLOCK)
	{
		QL_MQTT_LOG("wait subscrible result1");
    	ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);
    }
	if(ql_mqtt_publish(&mqtt_cli, TOPIC_CREATE_KEYS, "{}", 2, 1, 0, mqtt_requst_result_cb,NULL) == MQTTCLIENT_WOUNDBLOCK)
	{
    	QL_MQTT_LOG("wait publish result1");
    	ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);
    }
	else
	{
		QL_MQTT_LOG("publish CreateKeysAndCertificate failed ");
		g_state = PROV_STATE_FAILED;
		return;
	}
    g_state = PROV_STATE_WAIT_CERT;
    QL_MQTT_LOG( "Sent CreateKeysAndCertificate ");
}
 static char *build_entry_json(const log_entry_t *e, const char *device_name)
{
    char *buf = malloc(256);
    if (!buf) return NULL;

    snprintf(buf, 256,
        "{"
        "\"dev\":\"%s\","
        "\"ts\":\"%02d:%02d:%02d %02d-%02d-%04d\","       
        "\"evt\":%d,"
        "\"fault\":\"0x%02X\"," 
        "\"dur\":%d,"       
        "\"rt\":%d,"
        "\"pt\":%d,"
        "\"M1\":%d,"
        "\"M2\":%d,"
        "\"lat\":%f,"
        "\"lon\":%f"
        "}",
        g_ble_name,
        e->timestamp.hour,
        e->timestamp.min,
        e->timestamp.sec,
        e->timestamp.day,
        e->timestamp.month,
        2000 + e->timestamp.year,        
        e->event_type,
        e->fault_code,   
        e->duration_s,     
        e->res_run,
        e->res_pause,
        e->res_monitor1,
        e->res_monitor2,
		e->lat,
		e->lon
    );

    return buf;
} 

// ── Flush task — publishes unsent entries one by one ─────────────────────────
static void mqtt_flush_task(void *arg)
{

    // Mutex prevents two flush tasks running simultaneously
/*     if (ql_rtos_semaphore_wait(g_flush_mutex, 0) != true) {
        QL_MQTT_LOG( "Flush already running — skipping");
         vTaskDelete(NULL);
        return; 
    } */   
    //g_flush_running = true; //set it outside so that multiple tasks do not get created if context switch happens when g_flush_running is set to true but before the task is created
	char topic[MQTT_TOPIC_MAX_LEN];
	const char *thing_name = prov_get_thing_name();				
	snprintf(topic,sizeof(topic),"device/%s/telemetry",thing_name);						
	QL_MQTT_LOG( "MQTT topic: %s", topic);
	QL_MQTT_LOG( "Topic length: %d", strlen(topic));
/* 	log_entry_t e;
	char *json = build_entry_json(&e, "g_ble_name"); */
	log_entry_t log;

	while(read_unsent_data(&log))
	{
		char *json = build_entry_json(&log, g_ble_name);

		if(json == NULL)
		{
			QL_MQTT_LOG("json issue");
			break;
		}            

		if(ql_mqtt_publish(&mqtt_cli,topic,json,strlen(json),1,0,mqtt_requst_result_cb,NULL) == MQTTCLIENT_WOUNDBLOCK)
		{
			QL_MQTT_LOG("======wait publish result");
			ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);
			// MQTT ACK received
			log_metadata.send_index++;
			if (log_metadata.send_index >= MAX_RECORDS)
			{
				log_metadata.send_index = 0;
			}
			QL_MQTT_LOG("send_index SUCCESS = %d", log_metadata.send_index);
			save_metadata();
		}

		free(json);
	}
/* 	char *json = build_entry_json(arg, g_ble_name);
    if (!json) QL_MQTT_LOG("json issue");
	int sent_index_update=1;
	if(ql_mqtt_publish(&mqtt_cli, topic, json, strlen(json), 1, 0, mqtt_requst_result_cb,&sent_index_update) == MQTTCLIENT_WOUNDBLOCK)
	{
		QL_MQTT_LOG("======wait publish result");
		ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);
		QL_MQTT_LOG("-----SUCCESS PUBLISHED------");
		ql_rtos_task_sleep_s(10);
    }
 */

   /*  uint32_t published = 0;
    while (log_has_unsent() && g_mqtt_connected)
    {
        // Read one entry at a time — safe, no large malloc
        log_entry_t e;
        if (!log_read_next_unsent(&e)) {
            ESP_LOGE(TAG, "Failed to read unsent entry");
            break;
        }

        char *json = build_entry_json(&e, g_ble_name);
        if (!json) break;

        // QoS 1 publish — blocks until broker ACKs (or timeout)
        int msg_id = esp_mqtt_client_publish(
            g_mqtt_client,
            topic,
            json,
            strlen(json),
            MQTT_QOS,
            0   // retain = false
        );
        free(json);

        if (msg_id < 0) {
            ESP_LOGE(TAG, "Publish failed — will retry on next connect");
            break;
        }
        if (xSemaphoreTake(g_puback_sem, pdMS_TO_TICKS(10000)) != pdTRUE) {
	        ESP_LOGE(TAG, "PUBACK timeout — stopping flush, will retry");
	        break;
    		}
        // Advance sent_head only after successful publish
        log_mark_one_sent();
        published++;

        ESP_LOGI(TAG, "Published entry — msg_id=%d remaining=%lu",
                 msg_id, (unsigned long)log_get_count());

        // Small yield between entries — feeds WDT, allows other tasks
        vTaskDelay(pdMS_TO_TICKS(50));
    }

    ESP_LOGI(TAG, "Flush complete — %lu entries published", (unsigned long)published);

    g_flush_running = false;
    xSemaphoreGive(g_flush_mutex);
    vTaskDelete(NULL); */
	g_flush_running = false;
	ql_rtos_task_sleep_ms(50);
	ql_rtos_task_delete(mqtt_task_send);
}

void mqtt_log_write_and_send(log_event_t event, uint8_t fault_code,
                              uint16_t duration_s, log_settings_t *settings)
{
    // Always write to FAT first — data is safe even if MQTT fails
  //  log_write(event, fault_code, duration_s, settings);
	int err=0;
	QL_MQTT_LOG("yes sent %d,%d,%d",mqtt_connected,g_flush_running,g_mqtt_initialized);
    // Trigger flush if connected and not already flushing
	
	e.duration_s=duration_s;
	e.event_type=event;
	e.fault_code=fault_code;
    e.res_run       = settings ? settings->run_time      : 0,
    e.res_pause     = settings ? settings->pause_time    : 0,
    e.res_monitor1  = settings ? settings->monitor_time1 : 0,
    e.res_monitor2  = settings ? settings->monitor_time2 : 0,
	ql_rtos_mutex_lock(rtc_mutex, QL_WAIT_FOREVER);
	e.timestamp=rtc_time_1s;//rtc_get_date_time();
	ql_rtos_mutex_unlock(rtc_mutex);
	e.lat=sender_lat;
	e.lon=sender_lon;
	write_log(&e);
	QL_MQTT_LOG(
            "Time: %02d:%02d:%02d  Date: %02d/%02d/20%02d  WDay:%d",
            e.timestamp.hour, e.timestamp.min, e.timestamp.sec,
            e.timestamp.day, e.timestamp.month, e.timestamp.year, e.timestamp.weekday);
    if (mqtt_connected && !g_flush_running && g_mqtt_initialized==true) {
		g_flush_running = true;
		err = ql_rtos_task_create(&mqtt_task_send, 16*1024, APP_PRIORITY_NORMAL, "MqttSend", mqtt_flush_task, &e, 5);
		if(err != QL_OSI_SUCCESS)
		{
			QL_MQTT_LOG("mqtt_task_send init failed");
		}

    }
    // If not connected — data sits in FAT, flushed on next MQTT_EVENT_CONNECTED
}
void mqtt_manager_init()
{
	//int test_num = 0;
	int ret = MQTTCLIENT_SUCCESS;		
	QL_MQTT_LOG("==============mqtt_client1234_test================\n");
	const char *cert_ptr;
    const char *key_ptr;
	if (prov_is_done()) 
	{
    // Load permanent cert from NVS into module-level heap buffers
    // These must stay allocated as long as the MQTT client is running
		if (prov_load_permanent_cert(&g_perm_cert,&g_perm_key) >0) 
		{
			cert_ptr = g_perm_cert;
			key_ptr  = g_perm_key;
			int cert_len = strlen(cert_ptr);
			int key_len  = strlen(key_ptr);
			QL_MQTT_LOG("cert_len: %d", cert_len);
			QL_MQTT_LOG("key_len : %d", key_len);
			QL_MQTT_LOG( "Using permanent cert from NVS ");
		} 
		else 
		{
			// NVS read failed — this is a hard fault, log and use claim cert
			// This shouldn't happen if nvs_save_permanent succeeded
			QL_MQTT_LOG( "CRITICAL: prov_is_done but load failed — using claim cert");
			cert_ptr = (const char *)client_crt_buffer;          
			key_ptr  = (const char *)client_key_buffer;          
		}
    } 
	else 
	{
        // First boot — use embedded claim cert
        cert_ptr = (const char *)client_crt_buffer;        
        key_ptr  = (const char *)client_key_buffer;         
        QL_MQTT_LOG( "Using CLAIM cert — provisioning will run after connect");
    }
	const char *client_id;
    char claim_client_id[] = "ST_Timer_Claim_Client";   

    if (prov_is_done()) 
	{
        client_id = prov_get_thing_name();   //if no thing name some error code -send
        QL_MQTT_LOG( "Using Thing name as client_id: %s", client_id);
    } 
	else 
	{
        client_id = claim_client_id;
        QL_MQTT_LOG( "Using claim client_id: %s", client_id);
    }
	if(ql_mqtt_client_init(&mqtt_cli, sim_cid) != MQTTCLIENT_SUCCESS)
	{
		QL_MQTT_LOG("mqtt client init failed!!!!");
		return;
	}

	QL_MQTT_LOG("mqtt_cli:%d", mqtt_cli);
    client_info.keep_alive = 60;
    client_info.pkt_timeout = 10;//5
    client_info.retry_times = 3;
    client_info.clean_session = 1;
    client_info.will_qos = 0;
    client_info.will_retain = 0;
    client_info.will_topic = NULL;
    client_info.will_msg = NULL;
    client_info.client_id = client_id,//MQTT_CLIENT_IDENTITY;
    client_info.client_user = MQTT_CLIENT_USER;
    client_info.client_pass = MQTT_CLIENT_PASS;
    
    QL_MQTT_LOG("connect ssl onenet mode %d",is_user_onenet);
	struct mqtt_ssl_config_t quectel_ssl_cfg = {
				.ssl_ctx_id = 1,
#if USE_CRT_BUFFER
				.verify_level =MQTT_SSL_VERIFY_SERVER_CLIENT,
                .client_cert_type= QL_SSL_CLIENT_CERT_BUFFER,
                .cacert_buffer = root_ca_crt_buffer,
				.client_cert_path = (char*)cert_ptr,//client_crt_buffer,
				.client_key_path = (char*)key_ptr,//client_key_buffer,
#else
				.verify_level = MQTT_SSL_VERIFY_NONE,
				.cacert_path = NULL,
				.client_cert_path = NULL,
				.client_key_path = NULL,
#endif			
				.client_key_pwd = NULL,
				.ssl_version = QL_SSL_VERSION_ALL,
				.sni_enable = 0,
				.ssl_negotiate_timeout = QL_SSL_NEGOTIATE_TIME_DEF,
				.ignore_invalid_certsign = 0,
				.ignore_multi_certchain_verify = 0,
				.ignore_certitem = MBEDTLS_X509_BADCERT_NOT_TRUSTED|MBEDTLS_X509_BADCERT_EXPIRED|MBEDTLS_X509_BADCERT_FUTURE,
			}; 
		

        client_info.ssl_cfg = &quectel_ssl_cfg;		
		QL_MQTT_LOG("cert_ptr: %p", cert_ptr);
		QL_MQTT_LOG("key_ptr : %p", key_ptr);
		QL_MQTT_LOG("quectel_ssl_cfg.client_cert_path: %p", quectel_ssl_cfg.client_cert_path);
		QL_MQTT_LOG("quectel_ssl_cfg.client_key_path : %p", quectel_ssl_cfg.client_key_path);
        ret = ql_mqtt_connect(&mqtt_cli, MQTT_CLIENT_QUECTEL_SSL_URL, mqtt_connect_result_cb, NULL, (const struct mqtt_connect_client_info_t *)&client_info, mqtt_state_exception_cb);            
        ql_rtos_task_sleep_s(2);
		
		if(ret  == MQTTCLIENT_WOUNDBLOCK)
		{
			QL_MQTT_LOG("====wait connect result");
			ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);
			if(mqtt_connected == 0)
			{
				QL_MQTT_LOG("client deinit");
				ql_mqtt_client_deinit(&mqtt_cli);
				return;
			}
		}
		else
		{
			QL_MQTT_LOG("===mqtt connect failed ,ret = %d",ret);
			return;
		}

		ql_mqtt_set_inpub_callback(&mqtt_cli, mqtt_inpub_data_cb, NULL);
		if(mqtt_connected == 1)
		{
			if (!prov_is_done()) 
			{
				// ── First boot: claim cert session — run provisioning ──
				QL_MQTT_LOG( "Claim cert connected — starting provisioning");
				prov_start();//registers certs 
				while(start_reg==false)
				{
					ql_rtos_task_sleep_s(2);
				}
				send_register_thing();//register thing
				ql_rtos_task_sleep_s(20);
				if (prov_get_state() == PROV_STATE_WAIT_REGISTER ) //PROV_STATE_DONE
				{
	            QL_MQTT_LOG( "Provisioning done — reinitializing with permanent cert");

	            // Small delay — let AWS finish its internal state
				ql_rtos_task_sleep_s(10);			
	            // Tear down claim cert client completely
				if(mqtt_connected == 1 && ql_mqtt_disconnect(&mqtt_cli, mqtt_disconnect_result_cb, NULL) == MQTTCLIENT_WOUNDBLOCK){
					QL_MQTT_LOG("=====wait disconnect result");
					ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);
					ql_mqtt_client_deinit(&mqtt_cli);
				}
					           
	            mqtt_connected   = false;
	            g_mqtt_initialized = false;

	        }
	        else if (prov_get_state() == PROV_STATE_FAILED) 
			{
	            QL_MQTT_LOG( "Provisioning failed — will retry on next boot");
	            // Device stays connected with claim cert but can't publish logs
	            // Watchdog / reboot timer would trigger retry
	        }

			} 
			else 
			{
				// ── Normal operation: flush unsent log entries ──
				QL_MQTT_LOG( "Permanent cert connected — flushing logs");
				 char topic[MQTT_TOPIC_MAX_LEN];
				const char *thing_name = prov_get_thing_name();				
				snprintf(topic,sizeof(topic),"device/%s/telemetry",thing_name);						
				QL_MQTT_LOG( "MQTT topic: %s", topic);
				QL_MQTT_LOG( "Topic length: %d", strlen(topic));

/* 				if(ql_mqtt_publish(&mqtt_cli, topic, "finally worked mqtt cepl", strlen("finally worked mqtt cepl"), 1, 0, mqtt_requst_result_cb,NULL) == MQTTCLIENT_WOUNDBLOCK)
				{
					QL_MQTT_LOG("======wait publish result");
					ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);
					QL_MQTT_LOG("-----SUCCESS PUBLISHED------");
					ql_rtos_task_sleep_s(10);
    			} */
				snprintf(topic,sizeof(topic),"device/%s/cmd",thing_name);						
				QL_MQTT_LOG( "MQTT topic: %s", topic);
				if(ql_mqtt_sub_unsub(&mqtt_cli, topic, 1, mqtt_requst_result_cb,NULL, 1) == MQTTCLIENT_WOUNDBLOCK){
    				QL_MQTT_LOG("======wait subscrible result");
    				ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);
    			}
				g_mqtt_initialized=true;
			//  xTaskCreatePinnedToCore(mqtt_flush_task, "mqtt_flush",8192, NULL, 5, NULL, 0);
			}	
		}




}
static void mqtt_app_thread(void * arg)
{
	int ret = 0;
	int i = 0, run_num = 1;
	int profile_idx = 1;
    ql_data_call_info_s info;
	char ip4_addr_str[16] = {0};	
	uint8_t nSim = 0;
	
	ql_rtos_semaphore_create(&mqtt_semp, 0);
	//ql_rtos_task_sleep_s(10);

	QL_MQTT_LOG("========== mqtt demo start ==========");
	QL_MQTT_LOG("wait for network register done");
	//mqtt_manager_init();
	
	//ql_rtos_task_sleep_s(5);
/* 	read_provisioned_creds(g_thing_name);
	save_provisioned_creds("gagan_test_thing");
	prov_get_thing_name();
	read_provisioned_creds(g_thing_name); */	
	while((ret = ql_network_register_wait(nSim, 120)) != 0 && i < 10){
    	i++;
		ql_rtos_task_sleep_s(1);
	}
	if(ret == 0){
		i = 0;
		QL_MQTT_LOG("====network registered!!!!====");
	}else{
		QL_MQTT_LOG("====network register failure!!!!!====");
		goto exit;
	}

	ql_set_data_call_asyn_mode(nSim, profile_idx, 0);

	QL_MQTT_LOG("===start data call====");
	ret=ql_start_data_call(nSim, profile_idx, QL_PDP_TYPE_IP, "jionet", NULL, NULL, 0); //jionet
	QL_MQTT_LOG("===data call result:%d", ret);
	if(ret != 0)
	{
		QL_MQTT_LOG("====data call failure!!!!=====");
	}
	memset(&info, 0x00, sizeof(ql_data_call_info_s));
	
	ret = ql_get_data_call_info(nSim, profile_idx, &info);
	if(ret != 0){
		QL_MQTT_LOG("ql_get_data_call_info ret: %d", ret);
		ql_stop_data_call(nSim, profile_idx);
		goto exit;
	}
    QL_MQTT_LOG("info->profile_idx: %d", info.profile_idx);
	QL_MQTT_LOG("info->ip_version: %d", info.ip_version);
            
	QL_MQTT_LOG("info->v4.state: %d", info.v4.state); 
	inet_ntop(AF_INET, &info.v4.addr.ip, ip4_addr_str, sizeof(ip4_addr_str));
	QL_MQTT_LOG("info.v4.addr.ip: %s\r\n", ip4_addr_str);

	inet_ntop(AF_INET, &info.v4.addr.pri_dns, ip4_addr_str, sizeof(ip4_addr_str));
	QL_MQTT_LOG("info.v4.addr.pri_dns: %s\r\n", ip4_addr_str);

	inet_ntop(AF_INET, &info.v4.addr.sec_dns, ip4_addr_str, sizeof(ip4_addr_str));
	QL_MQTT_LOG("info.v4.addr.sec_dns: %s\r\n", ip4_addr_str);

	if(QL_DATACALL_SUCCESS != ql_bind_sim_and_profile(nSim, profile_idx, &sim_cid))
	{
		QL_MQTT_LOG("nSim or profile_idx is invalid!!!!");
		goto exit;//break;
	}
	mqtt_manager_init();
	
	while(1)
	{	
    
		while(mqtt_connected == 0 && g_mqtt_initialized==false)//provision done to be connected  or failed to connect 
		{
			ql_rtos_task_sleep_s(10);
			mqtt_manager_init();
		}
		QL_MQTT_LOG( "passed............................................");
		ql_rtos_task_sleep_s(20);
	//	rtc_get_date_time();
		//add a semaphore and release during send 
		//if in between mqtt fails disconnect due to network or other reasons and reconnect
		//rtc and memory ic 
    	/* while(test_num < 1 && mqtt_connected == 1){
    		if(ql_mqtt_sub_unsub(&mqtt_cli, "test1", 1, mqtt_requst_result_cb,NULL, 1) == MQTTCLIENT_WOUNDBLOCK){
    			QL_MQTT_LOG("======wait subscrible result");
    			ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);
    		}
    		if(ql_mqtt_publish(&mqtt_cli, "test", "hi, mqtt qos 0", strlen("hi, mqtt qos 0"), 0, 0, mqtt_requst_result_cb,NULL) == MQTTCLIENT_WOUNDBLOCK){
    			QL_MQTT_LOG("======wait publish result");
    			ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);
    		}
    		if(ql_mqtt_publish(&mqtt_cli, "test", "hi, mqtt qos 1", strlen("hi, mqtt qos 1"), 1, 0, mqtt_requst_result_cb,NULL) == MQTTCLIENT_WOUNDBLOCK){
    			QL_MQTT_LOG("======wait publish result");
    			ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);
    		}
     		if(ql_mqtt_publish(&mqtt_cli, "test", "hi, mqtt qos 2", strlen("hi, mqtt qos 2"), 2, 0, mqtt_requst_result_cb,NULL) == MQTTCLIENT_WOUNDBLOCK){//do not add qos 2
    			QL_MQTT_LOG("======wait publish result");
    			ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);
    		} 
    		ql_rtos_task_sleep_ms(5000);
     		if(ql_mqtt_sub_unsub(&mqtt_cli, "test1", 1, mqtt_requst_result_cb,NULL, 0) == MQTTCLIENT_WOUNDBLOCK){
    			QL_MQTT_LOG("=====wait unsubscrible result");
    			ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);
    		} 
    		test_num++;
    		ql_rtos_task_sleep_ms(500);
    	}
        
        if(mqtt_connected == 1 && ql_mqtt_disconnect(&mqtt_cli, mqtt_disconnect_result_cb, NULL) == MQTTCLIENT_WOUNDBLOCK){
            QL_MQTT_LOG("=====wait disconnect result");
            ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);
        }
		QL_MQTT_LOG("==============mqtt_client_test[%d] end=======%x=========\n",run_num,&mqtt_cli);
		ql_mqtt_client_deinit(&mqtt_cli);
		mqtt_connected = 0;
		run_num++;
		ql_rtos_task_sleep_s(1);
 */
QL_MQTT_LOG("==============mqtt_client_test[%d] end=======%x=========\n",run_num,&mqtt_cli);
	}
	
exit:

    ql_rtos_semaphore_delete(mqtt_semp);
    ql_rtos_task_delete(mqtt_task);	

   return;	
}


int ql_mqtt_app_init(void)
{
	QlOSStatus err = QL_OSI_SUCCESS;
	prov_init(); 

/*  	  uint8_t done = 0;
    ql_nvm_fwrite("prov_done",&done,sizeof(done),1);  */
	//ql_rtos_task_sleep_s(10);
	if(prov_is_done())
	{
		QL_MQTT_LOG("done ");
	}
	else
	{
		QL_MQTT_LOG("not done");
	}
    err = ql_rtos_task_create(&mqtt_task, 16*1024, APP_PRIORITY_ABOVE_NORMAL, "QmqttApp", mqtt_app_thread, NULL, 5);
	if(err != QL_OSI_SUCCESS)
    {
		QL_MQTT_LOG("mqtt_app init failed");
	}

	return err;
}

