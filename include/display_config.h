#pragma once
#include <stdint.h>

// Common to all displays in this household. Credentials stay in secrets.h.
constexpr char kTimezone[] = "UTC0";
constexpr char kCommandTopic[] = "huckleberry/diaper/command";
constexpr char kStatusTopic[] = "huckleberry/diaper/status";
constexpr char kCareStatus[]="huckleberry/care/status";
constexpr char kCareCommand[]="huckleberry/care/command";
constexpr char kCareAck[]="huckleberry/care/ack";
constexpr uint32_t kDisplaySleepAfterMs = 10UL * 60UL * 1000UL;
constexpr uint8_t kAwakeBacklightPercent = 58;
constexpr uint32_t kSummaryLifetimeMs = 180000;
constexpr uint32_t kReplyTimeoutMs = 15000;
constexpr uint32_t kWifiRetryMs = 30000;
constexpr uint32_t kMqttRetryMs = 5000;
constexpr uint32_t kMaxMqttRetryMs = 60000;
constexpr char kBuild[] = "2.2-night";
static_assert(kAwakeBacklightPercent > 0 && kAwakeBacklightPercent <= 100);
static_assert(kDisplaySleepAfterMs > 0);
