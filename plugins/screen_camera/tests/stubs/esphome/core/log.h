#pragma once
template<typename... Args> inline void log_args(Args...) {}
#define ESP_LOGI(...) log_args(__VA_ARGS__)
#define ESP_LOGE(...) log_args(__VA_ARGS__)
