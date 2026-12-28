//QOSA core definition header
#include "qosa_def.h"
//Include QOSA system API header
#include "qosa_sys.h"
//Include QOSA WLAN API header
#include "qosa_wlan.h"
//Include QOSA log system header file
#include "qosa_log.h"

//Define log information
#define QOS_LOG_TAG   LOG_TAG_DEMO

#include "unirtos_app_init_registry.h"

enum {
    UNIR_WLAN_STA_CASE,
    UNIR_WLAN_SOFTAP_CASE,
};

//Select STA or SoftAP
#define UNIR_WLAN_DEMO_CASE UNIR_WLAN_SOFTAP_CASE

//Configure the target AP. Use an empty password for an open network.
#define UNIR_WLAN_DEMO_STA_SSID     "your_ssid"
#define UNIR_WLAN_DEMO_STA_PASSWORD "your_password"

//Configure the local SoftAP. Use an empty password for an open network.
#define UNIR_WLAN_DEMO_AP_SSID     "UniRTOS_AP"
#define UNIR_WLAN_DEMO_AP_PASSWORD "ChangeMe123"
#define UNIR_WLAN_DEMO_AP_CHANNEL  6
#define UNIR_WLAN_DEMO_AP_IP       "192.168.4.1"

//Define WLAN task stack size and priority
#define UNIR_WLAN_DEMO_TASK_STACK_SIZE 4096
#define UNIR_WLAN_DEMO_TASK_PRIO QOSA_PRIORITY_NORMAL

static qosa_task_t g_unir_wlan_demo_task = QOSA_NULL;
static qosa_msgq_t g_unir_wlan_demo_queue = QOSA_NULL;

//Copy the event to the demo task without blocking the WLAN callback
static void unir_wlan_demo_status_cb(void *param)
{
    qosa_wlan_event_msg_t *msg = (qosa_wlan_event_msg_t *)param;

    if (msg != QOSA_NULL && g_unir_wlan_demo_queue != QOSA_NULL)
    {
        if (qosa_msgq_release(g_unir_wlan_demo_queue, sizeof(msg->event),
                              (qosa_uint8_t *)&msg->event, QOSA_NO_WAIT) != QOSA_ERROR_OK)
        {
            QLOGE("wlan event queue full, event=%d", msg->event);
        }
    }
}

//Read IP information only after the selected interface is ready
static void unir_wlan_demo_print_ip(qosa_wlan_mode_e mode)
{
    qosa_wlan_ip_status_t status = {0};
    const char *name = mode == QOSA_WLAN_MODE_AP ? "SoftAP" : "STA";
    qosa_wlan_errcode_e ret = qosa_wlan_get_ip_status(&status, mode);

    if (ret == QOSA_WLAN_SUCCESS)
    {
        QLOGV("%s IP=%s, gateway=%s, netmask=%s", name, status.ip, status.gw, status.netmask);
    }
    else
    {
        QLOGE("get %s IP failed, ret=%d", name, ret);
    }
}

//Start the selected WLAN mode and monitor WLAN events
static void unir_wlan_demo_process(void *ctx)
{
    //Map demo cases to SDK modes independently of their numeric values
    static const qosa_wlan_mode_e modes[] = {
        [UNIR_WLAN_STA_CASE] = QOSA_WLAN_MODE_STA,
        [UNIR_WLAN_SOFTAP_CASE] = QOSA_WLAN_MODE_AP,
    };
    const qosa_wlan_mode_e mode = modes[UNIR_WLAN_DEMO_CASE];
    qosa_wlan_network_t network = {.mode = mode};
    qosa_wlan_evt_e event;
    qosa_wlan_errcode_e ret;
    qosa_task_t task;

    (void)ctx;
    ret = qosa_wlan_driver_init();
    if (ret != QOSA_WLAN_SUCCESS)
    {
        QLOGE("wlan driver init failed, ret=%d", ret);
        goto exit_task;
    }

    //Prepare the queue before registering the callback
    if (qosa_msgq_create(&g_unir_wlan_demo_queue, sizeof(event), 8) != QOSA_ERROR_OK)
    {
        QLOGE("create wlan event queue failed");
        goto deinit_driver;
    }

    ret = qosa_wlan_register_status_cb(unir_wlan_demo_status_cb);
    if (ret != QOSA_WLAN_SUCCESS)
    {
        QLOGE("register wlan callback failed, ret=%d", ret);
        goto delete_queue;
    }

    //Pass only the configurations required by the selected mode
    if (mode == QOSA_WLAN_MODE_STA)
    {
        static qosa_wlan_sta_config_t sta_cfg = {
            .dhcp_enabled = QOSA_TRUE,
            .ssid = UNIR_WLAN_DEMO_STA_SSID,
            .pwd = UNIR_WLAN_DEMO_STA_PASSWORD,
            .ip.ipv4.addr_type = QOSA_WLAN_ADDR_TYPE_DHCP,
        };
        network.sta_cfg = &sta_cfg;
        QLOGV("wlan connecting to %s", sta_cfg.ssid);
    }
    else
    {
        static qosa_wlan_uap_config_t ap_cfg = {
            .ssid = UNIR_WLAN_DEMO_AP_SSID,
            .pwd = UNIR_WLAN_DEMO_AP_PASSWORD,
            .security = (sizeof(UNIR_WLAN_DEMO_AP_PASSWORD) - 1 == 0) ? QOSA_WLAN_SECURITY_NONE : QOSA_WLAN_SECURITY_WPA2,
            .channel = UNIR_WLAN_DEMO_AP_CHANNEL,
            .ip.ipv4 = {
                .addr_type = QOSA_WLAN_ADDR_TYPE_STATIC,
                .address = UNIR_WLAN_DEMO_AP_IP,
                .gateway = UNIR_WLAN_DEMO_AP_IP,
                .netmask = "255.255.255.0",
            },
        };
        network.uap_cfg = &ap_cfg;
        QLOGV("starting SoftAP %s, channel=%d", ap_cfg.ssid, ap_cfg.channel);
    }

    ret = qosa_wlan_start(&network);
    if (ret != QOSA_WLAN_SUCCESS)
    {
        QLOGE("wlan start failed, ret=%d", ret);
        goto stop_wlan;
    }

    //Handle STA and SoftAP events in the demo task
    while (qosa_msgq_wait(g_unir_wlan_demo_queue, (qosa_uint8_t *)&event,
                          sizeof(event), QOSA_WAIT_FOREVER) == QOSA_ERROR_OK)
    {
        switch (event)
        {
            case QOSA_WLAN_EVT_STA_CONNECTED:
                QLOGV("wlan connected, waiting for IP");
                break;
            case QOSA_WLAN_EVT_STA_GOT_IP:
                unir_wlan_demo_print_ip(QOSA_WLAN_MODE_STA);
                break;
            case QOSA_WLAN_EVT_STA_PASSWORD_WRONG:
                QLOGE("wlan wrong password");
                break;
            case QOSA_WLAN_EVT_STA_NO_AP_FOUND:
                QLOGE("wlan AP not found");
                break;
            case QOSA_WLAN_EVT_STA_CONNECT_FAILED:
                QLOGE("wlan connection failed");
                break;
            case QOSA_WLAN_EVT_STA_BEACON_LOSE:
            case QOSA_WLAN_EVT_STA_DISCONNECTED:
                QLOGV("wlan disconnected, event=%d", event);
                break;
            case QOSA_WLAN_EVT_AP_STARTED:
                QLOGV("SoftAP started");
                unir_wlan_demo_print_ip(QOSA_WLAN_MODE_AP);
                break;
            case QOSA_WLAN_EVT_AP_ASSOCIATED:
                QLOGV("SoftAP client associated");
                break;
            case QOSA_WLAN_EVT_AP_CONNECTED:
                QLOGV("SoftAP client connected");
                break;
            case QOSA_WLAN_EVT_AP_DISCONNECTED:
                QLOGV("SoftAP client disconnected");
                break;
            case QOSA_WLAN_EVT_AP_CONNECT_FAILED:
                QLOGE("SoftAP client connection failed");
                break;
            case QOSA_WLAN_EVT_AP_STOPPED:
                QLOGV("SoftAP stopped");
                break;
            default:
                break;
        }
    }

    QLOGE("wait for wlan event failed");
stop_wlan:
    qosa_wlan_register_status_cb(QOSA_NULL);
    qosa_wlan_stop(network.mode);
delete_queue:
    qosa_msgq_delete(g_unir_wlan_demo_queue);
    g_unir_wlan_demo_queue = QOSA_NULL;
deinit_driver:
    qosa_wlan_driver_deinit();
exit_task:
    task = g_unir_wlan_demo_task;
    g_unir_wlan_demo_task = QOSA_NULL;
    qosa_task_delete(task);
}

//Initialization function for the WLAN demo
void unir_wlan_demo_init(void)
{
    QLOGV("enter wlan demo !!!");
    if (g_unir_wlan_demo_task == QOSA_NULL)
    {
        int ret = qosa_task_create(
            &g_unir_wlan_demo_task,                //Task handle pointer
            UNIR_WLAN_DEMO_TASK_STACK_SIZE,        //Task stack size
            UNIR_WLAN_DEMO_TASK_PRIO,              //Task priority
            "unir_wlan_demo",                      //Task name
            unir_wlan_demo_process,                //Task handler
            QOSA_NULL);                            //Task parameter
        if (ret != QOSA_ERROR_OK)
        {
            QLOGE("create wlan task failed, ret=%d", ret);
        }
    }
}
UNIRTOS_APP_EXPORT(700, "unir_wlan_demo", unir_wlan_demo_init);
