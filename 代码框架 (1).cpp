#include "headers.h"


extern "C"
{
  void app_main(void);
}

static void event_handler(void *arg, esp_event_base_t event_base,
                          int32_t event_id, void *event_data)
{
  if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_SCAN_DONE)
  {
    Scan_Done_Flag = true;
  }
}

void ie_callback(void *buffer, wifi_vendor_ie_type_t type, const uint8_t sa[6], const vendor_ie_data_t *vnd_ie, int rssi)
{
  if (type == WIFI_VND_IE_TYPE_PROBE_RESP && vnd_ie->element_id == WIFI_VENDOR_IE_ELEMENT_ID)
  {
	//回调处理AP返回的probe response帧中的vsie内容
  }
}

void wifi_init()
{
  ESP_ERROR_CHECK(nvs_flash_init());
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());
  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&cfg));
  ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
  ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, NULL));
  ESP_ERROR_CHECK(esp_wifi_set_vendor_ie_cb(ie_callback, NULL));
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  ESP_ERROR_CHECK(esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20));
  ESP_ERROR_CHECK(esp_wifi_start());
}

esp_err_t wifi_startScanner(bool show_hidden, bool passive, bool block, uint8_t *ssid, uint8_t *bssid, uint8_t channel, uint32_t max_ms_per_chan)
{
  wifi_scan_config_t scanCfg;
  scanCfg.ssid = ssid;       // NULL
  scanCfg.bssid = bssid;     // NULL
  scanCfg.channel = channel; // 0
  scanCfg.show_hidden = show_hidden;
  if (passive)
  {
    scanCfg.scan_type = WIFI_SCAN_TYPE_PASSIVE;
    scanCfg.scan_time.passive = max_ms_per_chan;
  }
  else
  {
    scanCfg.scan_type = WIFI_SCAN_TYPE_ACTIVE;
    scanCfg.scan_time.active.min = min_ms_per_chan;
    scanCfg.scan_time.active.max = max_ms_per_chan;
  }
  return esp_wifi_scan_start(&scanCfg, block); //true block false unblock
}

bool getAPmsg()
{
  uint16_t number = DEFAULT_SCAN_LIST_SIZE;
  wifi_ap_record_t ap_info[DEFAULT_SCAN_LIST_SIZE];
  uint16_t ap_count = 0;
  memset(ap_info, 0, sizeof(ap_info));
  ESP_ERROR_CHECK(esp_wifi_scan_get_ap_records(&number, ap_info));
  ESP_ERROR_CHECK(esp_wifi_scan_get_ap_num(&ap_count));
  printf("ap_count:%d\n", ap_count);
  for (int i = 0; (i < DEFAULT_SCAN_LIST_SIZE) && (i < ap_count); i++)
  {
	//
  }
  return false;
}


void TransTask(void *arg)
{
  
  //数据获取（读取数据/预定义的数据）

  //数据排版（按照定义的格式连起来）

  //数据填充（通过VSIE填入probe request帧）
  esp_wifi_set_vendor_ie(true, WIFI_VND_IE_TYPE_PROBE_REQ, WIFI_VND_IE_ID_0, vendor_data_1);

  //主动扫描触发发包
  wifi_startScanner(false, false, false, APssid, APbssid, APchannel, max_ms_per_chan);

  //收包处理回调（在回调中获取Probe response帧中返回信息）

  //判断发包是否成功（通过比较seq和ack）
  
  vTaskDelete(NULL);
}

void app_main(void)
{
  wifi_init();
  xTaskCreate(TransTask, "wifi_iot", 4096, NULL, 5, NULL);
}
