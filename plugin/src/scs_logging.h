#pragma once
#include <string>
#include <cstdarg>
#include <scs_sdk/scssdk_telemetry.h>

namespace scs_logging
{
    inline scs_log_t g_scs_log_fn = nullptr;
    inline std::string g_prefix = "[ETS2_MMI] ";

    inline void init(const scs_telemetry_init_params_t* const params, const std::string& prefix = "[ETS2_MMI] ")
    {
        if (params)
        {
            const auto* v101 = reinterpret_cast<const scs_telemetry_init_params_v101_t*>(params);
            g_scs_log_fn = v101->common.log;
        }
        g_prefix = prefix + " ";
    }

    inline void scs_log(const scs_log_type_t type, const char* const format, ...)
    {
        if (!g_scs_log_fn) return;

        char buffer[1024]{};
        va_list args;
        va_start(args, format);
        vsnprintf(buffer, sizeof(buffer), format, args);
        va_end(args);

        std::string full_msg = g_prefix + buffer;
        g_scs_log_fn(type, full_msg.c_str());
    }
}
