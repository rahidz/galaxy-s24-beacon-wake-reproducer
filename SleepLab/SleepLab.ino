// USB-controlled home AP. One association; no credentials in flash.
#include <esp_event.h>
#include <esp_netif.h>
#include <esp_wifi.h>
#include <esp_timer.h>

char mode = '-';
uint32_t updates, last, worst, seq, gap;
volatile uint32_t joins, leaves;
uint8_t tag[31] = {221, 29, 2, 0x52, 0x42, 1};
bool started;
uint16_t interval;

void event(void*, esp_event_base_t, int32_t id, void*) {
  if (id == WIFI_EVENT_AP_STACONNECTED) ++joins;
  if (id == WIFI_EVENT_AP_STADISCONNECTED) ++leaves;
}

void start(const char* pass) {
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());
  esp_netif_create_default_wifi_ap();
  wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&init));
  ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
  ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,event,nullptr));
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
  wifi_config_t cfg{};
  strcpy((char*)cfg.ap.ssid,"XiaoSleepLab");
  strcpy((char*)cfg.ap.password,pass);
  cfg.ap.channel=1;
  cfg.ap.max_connection=1;
  cfg.ap.authmode=WIFI_AUTH_WPA2_PSK;
  cfg.ap.beacon_interval=100;
  cfg.ap.dtim_period=1;
  ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP,&cfg));
  ESP_ERROR_CHECK(esp_wifi_start());
  ESP_ERROR_CHECK(esp_wifi_set_country_code("US",false));
  ESP_ERROR_CHECK(esp_wifi_set_band_mode(WIFI_BAND_MODE_5G_ONLY));
  cfg.ap.channel=40;
  ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP,&cfg));
  ESP_ERROR_CHECK(esp_wifi_set_protocol(WIFI_IF_AP,WIFI_PROTOCOL_11A|WIFI_PROTOCOL_11N|WIFI_PROTOCOL_11AC));
  ESP_ERROR_CHECK(esp_wifi_get_config(WIFI_IF_AP,&cfg));
  interval=cfg.ap.beacon_interval;
  started=true;
  mode='n';
}

void clearTag() {
  ESP_ERROR_CHECK(esp_wifi_set_vendor_ie(false,WIFI_VND_IE_TYPE_BEACON,WIFI_VND_IE_ID_0,nullptr));
}

void refresh(bool varying) {
  uint32_t value=varying ? ++seq : 0;
  memcpy(tag+17,&value,4);
  if (varying) esp_fill_random(tag+23,8);
  else memset(tag+23,0,8);
  uint32_t begin=micros();
  if (mode=='f'||mode=='v') clearTag();
  ESP_ERROR_CHECK(esp_wifi_set_vendor_ie(true,WIFI_VND_IE_TYPE_BEACON,WIFI_VND_IE_ID_0,tag));
  ++updates;
  uint32_t now=micros();
  if (now-begin>gap) gap=now-begin;
  if (last && now-last>worst) worst=now-last;
  last=now;
}

void status() {
  wifi_sta_list_t list{};
  uint8_t ch=0;
  wifi_second_chan_t secondary;
  if (started) {
    ESP_ERROR_CHECK(esp_wifi_ap_get_sta_list(&list));
    ESP_ERROR_CHECK(esp_wifi_get_channel(&ch,&secondary));
  }
  Serial.printf("LAB us=%llu mode=%c channel=%u tu=%u clients=%d joins=%u leaves=%u writes=%u worst_us=%u gap_us=%u\n",
    (unsigned long long)esp_timer_get_time(),mode,ch,interval,list.num,joins,leaves,updates,worst,gap);
}

void setup() {
  Serial.begin(115200);
}

void loop() {
  if (Serial.available()) {
    String line=Serial.readStringUntil('\n');
    char c=line[0];
    if (c=='p' && !started && line.length()==25) start(line.c_str()+1);
    else if (started && (c=='n'||c=='f'||c=='v')) {
      last=worst=updates=gap=0;
      if (c!='n') refresh(c=='v');
      else if (mode!='n') clearTag();
      mode=c;
    }
    status();
  }
  // Same write cadence in both fixed and varying legs, faster than the beacon period.
  if ((mode=='v'||mode=='f') && uint32_t(micros()-last)>=50000) refresh(mode=='v');
  delay(2);
}
