#pragma once
namespace rrv {
void logf(const char* format, ...) __attribute__((format(printf, 1, 2)));  // to ux0:data/RRV/log.txt
}
