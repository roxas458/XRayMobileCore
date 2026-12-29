#pragma once
#include <os/log.h>
#include <os/signpost.h>
namespace xrmobile {
class IOSSubsystemTrace {
    os_log_t log_;
    os_signpost_id_t id_;
    const char* label_;
    bool active_;
public:
    explicit IOSSubsystemTrace(const char* label) : log_(channel()), id_(OS_SIGNPOST_ID_INVALID), label_(label), active_(os_signpost_enabled(log_)) {
        if (active_) { id_=os_signpost_id_generate(log_); os_signpost_interval_begin(log_,id_,"Engine subsystem","%{public}s",label_); }
    }
    ~IOSSubsystemTrace() { if(active_) os_signpost_interval_end(log_,id_,"Engine subsystem","%{public}s",label_); }
    IOSSubsystemTrace(const IOSSubsystemTrace&)=delete;
private:
    static os_log_t channel() { static os_log_t log=os_log_create("org.xraymobile.core","subsystems"); return log; }
};
}
#define XR_IOS_PROFILE_SCOPE(label) xrmobile::IOSSubsystemTrace xr_ios_trace_scope(label)
