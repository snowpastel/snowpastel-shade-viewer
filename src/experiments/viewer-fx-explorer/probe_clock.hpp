#pragma once
#include <map>
#include <cstdint>
#include <random>
namespace state_probe {
struct clock_value { unsigned frame; float milliseconds; int random; };
inline std::map<const void *,clock_value> clocks;
inline uint64_t dispatch_calls=0;
inline std::map<const void *,std::minstd_rand> rngs;
}
