#import <TgVoipWebrtc/TGCallsRuntimeOptionsBridge.h>

#include "CallsRuntimeSwitches.h"
#include "VideoCaptureInterfaceImpl.h"
#include "rtc_base/socket_net_service_type.h"

@implementation TGCallsRuntimeOptionsBridge

+ (void)setHardwareCropEnabled:(BOOL)enabled {
    tgcalls::CallsRuntimeSwitches::setHardwareCrop(enabled);
}

+ (void)setNativeDecodeFormatEnabled:(BOOL)enabled {
    tgcalls::CallsRuntimeSwitches::setNativeDecodeFormat(enabled);
}

+ (void)setScreencastHardwareEncoderEnabled:(BOOL)enabled {
    tgcalls::CallsRuntimeSwitches::setScreencastHardwareEncoder(enabled);
}

+ (void)setNetworkPriorityEnabled:(BOOL)enabled {
    tgcalls::CallsRuntimeSwitches::setNetworkPriority(enabled);
}

+ (void)setSpatialVoicesDegrees:(NSInteger)degrees {
    tgcalls::CallsRuntimeSwitches::setSpatialVoicesDegrees((int)degrees);
}

+ (void)setGroupNoiseMode:(NSInteger)mode {
    tgcalls::CallsRuntimeSwitches::setGroupNoiseMode((int)mode);
}

+ (void)setThermalVideoLadderEnabled:(BOOL)enabled {
    tgcalls::CallsRuntimeSwitches::setThermalVideoLadder(enabled);
    tgcalls::VideoCaptureInterfaceImpl::reapplyOutputFormatForAll();
}

+ (void)setThermalLevel:(NSInteger)level {
    tgcalls::VideoCaptureInterfaceImpl::setThermalLevelForAll((int)level);
}

+ (void)setLivestreamVideoSuspended:(BOOL)suspended {
    tgcalls::CallsRuntimeSwitches::setLivestreamVideoSuspended(suspended);
}

@end
