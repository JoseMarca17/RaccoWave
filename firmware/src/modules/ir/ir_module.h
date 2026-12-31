#pragma once

#include "../../core/module.h"
#include "ir_rx.h"
#include "ir_tx.h"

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
    bool isActive() const override { return _rx.isActive(); }

private:
    IrRx _rx;
    IrTx _tx;
};
