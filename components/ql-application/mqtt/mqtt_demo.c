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

#include "ql_ssl.h"

#define QL_MQTT_LOG_LEVEL	            QL_LOG_LEVEL_INFO
#define QL_MQTT_LOG(msg, ...)			QL_LOG(QL_MQTT_LOG_LEVEL, "ql_MQTT", msg, ##__VA_ARGS__)
#define QL_MQTT_LOG_PUSH(msg, ...)	    QL_LOG_PUSH("ql_MQTT", msg, ##__VA_ARGS__)
static ql_task_t mqtt_task = NULL;

#define MQTT_CLIENT_IDENTITY        "quectel_01"
#define MQTT_CLIENT_USER            ""
#define MQTT_CLIENT_PASS            ""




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
static int  mqtt_connected = 0;

#if USE_CRT_BUFFER
char *root_ca_crt_buffer=" -----BEGIN CERTIFICATE-----\r\n\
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
MIIDWTCCAkGgAwIBAgIUdaPuaxWsmDyMyYaMa/rjU3iSTVAwDQYJKoZIhvcNAQEL\r\n\
BQAwTTFLMEkGA1UECwxCQW1hem9uIFdlYiBTZXJ2aWNlcyBPPUFtYXpvbi5jb20g\r\n\
SW5jLiBMPVNlYXR0bGUgU1Q9V2FzaGluZ3RvbiBDPVVTMB4XDTI2MDYxMTA3NDA1\r\n\
MFoXDTQ5MTIzMTIzNTk1OVowHjEcMBoGA1UEAwwTQVdTIElvVCBDZXJ0aWZpY2F0\r\n\
ZTCCASIwDQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBAMAN6xarLdBGVPnBCzIu\r\n\
NbEIZBLJnnvK93B73egvTnUuSDG4f8sFPH17qeUOBDw3K9Vrg21i/mMrdnNKxHHl\r\n\
J1mokvq9cHcp9TEXuaUrD3jP2N2l16j4oUEGo985mFHr+v5nLC6e0/qfsSJ+onFM\r\n\
2eMAcIxNdLPcXswMVbIwVQxwYypbo1mRw60DH4e1tigaEDYb81wVdZFgbLcVnDSU\r\n\
dVIuNXuGQa/X0oxiZ4yorI7PPzBaHXmIL5cN73rNRGPEWWlHv4vLcEPToERO2K22\r\n\
p6FoBtBrrBxm7brbLj1PLM2I8nWCzpUykJyQWHH82fNkVvfIdqH7M3YHdL+Wb7Ha\r\n\
iPMCAwEAAaNgMF4wHwYDVR0jBBgwFoAUyIfpOQhsLgX8Lzs+VE11LEW4KCQwHQYD\r\n\
VR0OBBYEFEH/u89oZvJYugQXQViDmxpkIjdpMAwGA1UdEwEB/wQCMAAwDgYDVR0P\r\n\
AQH/BAQDAgeAMA0GCSqGSIb3DQEBCwUAA4IBAQBzEjlD2L9ShLShzYVGy99F/rXe\r\n\
GeQKWcu0QPTBFPyTqLM2Y9LPr8YsGN+ZBCCLgUjlmr7lG7DcTr0vk8ban8dh3U5w\r\n\
BU6gRJcBcDEPOgRwJ+hioxgXb0QBJuMiDu/NauQC+++SKfhC4H6AqMa0CoHSQhMn\r\n\
CCANhlqYIE9so6TAAdFuonCcu5pkuoHZQL44QrpFAoL5TNUN5pi9BBD+fp9GNLCL\r\n\
FubmP1/bBKneVE3ZYqy4+al3XvxOhn5HQIdYq3WjZ4gcboE53Yie+whc8fyTnqGT\r\n\
CYF92w+HqhTCbe5vhrIVnzYPuwh8WKojC0/tbl1PZ2U/7f8/6qmxAKkBQENZ\r\n\
-----END CERTIFICATE-----";

char *client_key_buffer= "-----BEGIN RSA PRIVATE KEY-----\r\n\
MIIEpAIBAAKCAQEAwA3rFqst0EZU+cELMi41sQhkEsmee8r3cHvd6C9OdS5IMbh/\r\n\
ywU8fXup5Q4EPDcr1WuDbWL+Yyt2c0rEceUnWaiS+r1wdyn1MRe5pSsPeM/Y3aXX\r\n\
qPihQQaj3zmYUev6/mcsLp7T+p+xIn6icUzZ4wBwjE10s9xezAxVsjBVDHBjKluj\r\n\
WZHDrQMfh7W2KBoQNhvzXBV1kWBstxWcNJR1Ui41e4ZBr9fSjGJnjKisjs8/MFod\r\n\
eYgvlw3ves1EY8RZaUe/i8twQ9OgRE7YrbanoWgG0GusHGbtutsuPU8szYjydYLO\r\n\
lTKQnJBYcfzZ82RW98h2ofszdgd0v5ZvsdqI8wIDAQABAoIBAHtFM7y0GM7TJd28\r\n\
04Pc9ydvPFR2xtusVhAD4VYTbyd1km8ffh8AeGgOhOj5iyxfOSpePNhsLt3WWsv7\r\n\
lIWKUSySL+zyxQonizJ8iPMD5YVk20zBEuBo3Y/QRESWQjdq4QqDjG9MEMGP2HFM\r\n\
mNViP4Qdlx/m415CtzH/RM3/icdWCgu5Sy3oFYMtA11V8/Jfa4fONYUPi6eZe/9c\r\n\
26/CuAiRMILePloJde1V4/x5Uue9vgUoyIYr7j3UxT/KMbsM3zYsNvni8/sBh7H5\r\n\
YvA9FBy1ADTDpTOLHSbS9OMiJV/9MnT7zSDrYruXwfp7Q4g2pF/UzXWiRG9nv7Ht\r\n\
C/e2O/ECgYEA8bodHaEjLu4lr1xzHspmsYU/PoVKbzLvkvf0oLhZhNdvQ7xe4Ue6\r\n\
BT3Ht69oO5Qpc400iullR/+H3i4Au1iC8UwulL0lrUKQLOlF92ccodWgbPJb8hhZ\r\n\
RZn6nLr39eh0d2nKbqZDajTD02tz7YE9w9Rm6PUTNqSstNAO2MALemsCgYEAy2T3\r\n\
E05JnorKoTNHgDUeQXcjxL7n5ENaHD2+xORG6uKGp/Y88YJagI3OfM1RMXqweLAr\r\n\
7yJ8QQ+b6Lp/zuheL1hJUTuC1gX7o8cDz5+D72CNjhYyq+6d/vkz/pvs3iNwGyTz\r\n\
ULI2e+lO6TJYXvENFwC7wXNu8j+ryCW81Drw3ZkCgYEA5ZWz86FJDljH2B9Bg5wP\r\n\
H0oEAHiOcsD5BCiW4lNVSrNnDPmLUAJU7od3+cESiYu2NvaFUe5M8K4FOIOO1GFD\r\n\
tLR7hW+EqmOPFejVOB5p9lc00GT76RsxJscRXOzDd365p3UF/EPTwbqtx07GQ2y9\r\n\
4hIJT/b8saiEFBOMFleIT1MCgYEAsG8q7PJSZlcbIu6qrYpmbn985aR838OVHT5q\r\n\
h71Fz2clS/oML6vV+gIJBrXMItG811RrKAuQIZf6tM1jJQbo/MTnBLJM8n9KJG30\r\n\
3lwPRM1KveB/oCljoNRnyAtWU/QFwWYyMuQE40QlkaB8jA8qPbQDKvKJYVbeGsax\r\n\
oKBoZLECgYAS9cf50j+v8zVNU+psn2fJSUxoLZSUjUxqfeuV/G9Uraq4RlciHMNj\r\n\
iDrBuD2ULaYO7Vdbp0TP5c4pyDOkMENYAbgZe14VuMcDyN4hVskCWcY9H4ymPnun\r\n\
Yr/XdOLvJZJZ9ZgOXpfzA27HAduSXyMWvXwf5npzEGAxECMxLokOzQ==\r\n\
-----END RSA PRIVATE KEY-----";
#endif

static void mqtt_state_exception_cb(mqtt_client_t *client)
{
	QL_MQTT_LOG("mqtt session abnormal disconnect");
	mqtt_connected = 0;
}

static void mqtt_connect_result_cb(mqtt_client_t *client, void *arg, mqtt_connection_status_e status)
{
	QL_MQTT_LOG("status: %d", status);
	if(status == 0){
		mqtt_connected = 1;
	}
	ql_rtos_semaphore_release(mqtt_semp);
}

static void mqtt_requst_result_cb(mqtt_client_t *client, void *arg,int err)
{
	QL_MQTT_LOG("err: %d", err);
	
	ql_rtos_semaphore_release(mqtt_semp);
}

static void mqtt_inpub_data_cb(mqtt_client_t *client, void *arg, int pkt_id, const char *topic, const unsigned char *payload, unsigned short payload_len)
{
	QL_MQTT_LOG("topic: %s", topic);
	QL_MQTT_LOG("payload: %s", payload);
}

static void mqtt_disconnect_result_cb(mqtt_client_t *client, void *arg,int err){
	QL_MQTT_LOG("err: %d", err);
	
	ql_rtos_semaphore_release(mqtt_semp);
}
static void mqtt_app_thread(void * arg)
{
	int ret = 0;
	int i = 0, run_num = 1;
	int profile_idx = 1;
    ql_data_call_info_s info;
	char ip4_addr_str[16] = {0};
	mqtt_client_t  mqtt_cli;
	uint8_t nSim = 0;
	uint16_t sim_cid;
    struct mqtt_connect_client_info_t  client_info = {0};
  /*   char *token = NULL; */
    int is_user_onenet = 0;
	ql_rtos_semaphore_create(&mqtt_semp, 0);
	ql_rtos_task_sleep_s(10);

/*     char* client_id = (char*)malloc(256);
    char* client_user = (char*)malloc(256);
    char* client_pass = (char*)malloc(256); */
    
	QL_MQTT_LOG("========== mqtt demo start ==========");
	QL_MQTT_LOG("wait for network register done");
		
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
	ret=ql_start_data_call(nSim, profile_idx, QL_PDP_TYPE_IP, "jionet", NULL, NULL, 0); 
	QL_MQTT_LOG("===data call result:%d", ret);
	if(ret != 0){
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

	
	while(run_num <= 5)
	{	
        int test_num = 0;
        int case_id = 0;
        if(is_user_onenet != 1)
        {   
            case_id = run_num%2;
        }

		int ret = MQTTCLIENT_SUCCESS;
		
		QL_MQTT_LOG("==============mqtt_client_test[%d]================\n",run_num);

		if(QL_DATACALL_SUCCESS != ql_bind_sim_and_profile(nSim, profile_idx, &sim_cid))
		{
			QL_MQTT_LOG("nSim or profile_idx is invalid!!!!");
			break;
		}
		
		if(ql_mqtt_client_init(&mqtt_cli, sim_cid) != MQTTCLIENT_SUCCESS){
			QL_MQTT_LOG("mqtt client init failed!!!!");
			break;
		}

		QL_MQTT_LOG("mqtt_cli:%d", mqtt_cli);


        client_info.keep_alive = 60;
    	client_info.pkt_timeout = 5;
    	client_info.retry_times = 3;
        client_info.clean_session = 1;
        client_info.will_qos = 0;
        client_info.will_retain = 0;
        client_info.will_topic = NULL;
        client_info.will_msg = NULL;
        client_info.client_id = MQTT_CLIENT_IDENTITY;
        client_info.client_user = MQTT_CLIENT_USER;
        client_info.client_pass = MQTT_CLIENT_PASS;
        
        QL_MQTT_LOG("connect ssl %d onenet mode %d",case_id,is_user_onenet);
/* 		if(case_id == 0){
			client_info.ssl_cfg = NULL;
			ret = ql_mqtt_connect(&mqtt_cli, MQTT_CLIENT_QUECTEL_URL , mqtt_connect_result_cb, NULL, (const struct mqtt_connect_client_info_t *)&client_info, mqtt_state_exception_cb);
		}else{ */
			struct mqtt_ssl_config_t quectel_ssl_cfg = {
				.ssl_ctx_id = 1,
#if USE_CRT_BUFFER
				.verify_level = MQTT_SSL_VERIFY_SERVER_CLIENT,
                .client_cert_type= QL_SSL_CLIENT_CERT_BUFFER,
                .cacert_buffer = root_ca_crt_buffer,
				.client_cert_path = client_crt_buffer,
				.client_key_path = client_key_buffer,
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
            ret = ql_mqtt_connect(&mqtt_cli, MQTT_CLIENT_QUECTEL_SSL_URL, mqtt_connect_result_cb, NULL, (const struct mqtt_connect_client_info_t *)&client_info, mqtt_state_exception_cb);
            
            
		//}
		if(ret  == MQTTCLIENT_WOUNDBLOCK){
			QL_MQTT_LOG("====wait connect result");
			ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);
			if(mqtt_connected == 0){
				ql_mqtt_client_deinit(&mqtt_cli);
				break;
			}
		}else{
			QL_MQTT_LOG("===mqtt connect failed ,ret = %d",ret);
			break;
		}

		ql_mqtt_set_inpub_callback(&mqtt_cli, mqtt_inpub_data_cb, NULL);
   
    	while(test_num < 1 && mqtt_connected == 1){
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
/*     		if(ql_mqtt_publish(&mqtt_cli, "test", "hi, mqtt qos 2", strlen("hi, mqtt qos 2"), 2, 0, mqtt_requst_result_cb,NULL) == MQTTCLIENT_WOUNDBLOCK){
    			QL_MQTT_LOG("======wait publish result");
    			ql_rtos_semaphore_wait(mqtt_semp, QL_WAIT_FOREVER);
    		} */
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
        if(is_user_onenet == 1)
        {
            break;
        }
	}
	
exit:

    ql_rtos_semaphore_delete(mqtt_semp);
    ql_rtos_task_delete(mqtt_task);	

   return;	
}


int ql_mqtt_app_init(void)
{
	QlOSStatus err = QL_OSI_SUCCESS;
	
    err = ql_rtos_task_create(&mqtt_task, 16*1024, APP_PRIORITY_ABOVE_NORMAL, "QmqttApp", mqtt_app_thread, NULL, 5);
	if(err != QL_OSI_SUCCESS)
    {
		QL_MQTT_LOG("mqtt_app init failed");
	}

	return err;
}

