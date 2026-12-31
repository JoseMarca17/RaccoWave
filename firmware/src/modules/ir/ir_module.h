#pragma once

#include "../../core/module.h"
#include <IRrecv.h>
#include <IRsend.h>

// Adapted headless from Bruce:
//   firmware/src/modules/ir/ir_read.{h,cpp}
//   firmware/src/modules/ir/custom_ir.cpp
//   firmware/src/core/serial_commands/ir_commands.cpp
class IrModule : public IModule {
public:
    const char *id() const override { return "ir"; }
    const char *cmdPrefix() const override { return "IR_"; }
    void appendCapabilities(JsonArray &caps) const override;

    void setup() override;
    void stop() override;
    bool handleCommand(
        uint8_t frameId,
        const char *cmd,
        JsonObjectConst args,
        JsonDocument &reply
    ) override;
    void tick() override;
    bool isActive() const override { return _rxActive; }

private:
    bool _rxActive = false;
    bool _rxRaw = false;
    IRrecv *_recv = nullptr;
    IRsend *_send = nullptr;
    decode_results _results;
};

