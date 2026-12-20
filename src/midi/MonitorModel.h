#pragma once

#include "RawMidi.h"
#include <deque>
#include <juce_core/juce_core.h>
#include <vector>

namespace cartucho {

class MonitorModel final {
  public:
    struct Row {
        juce::String device;
        juce::String type;
        int channel = 0;
        int number = 0;
        juce::String value;
    };

    void append(const RawMidi &message, const std::vector<juce::String> &deviceNames) {
        Row row;
        if (message.device < deviceNames.size())
            row.device = deviceNames[message.device];
        if (row.device.isEmpty())
            row.device = "Dispositivo " + juce::String(message.device);
        if (message.size > 0) {
            const auto status = message.bytes[0];
            row.channel = (status & 0x0f) + 1;
            row.number = message.size > 1 ? message.bytes[1] : 0;
            const int value = message.size > 2 ? message.bytes[2] : 0;
            switch (status & 0xf0) {
            case 0x80:
                row.type = "Nota off";
                row.value = juce::String(value);
                break;
            case 0x90:
                row.type = value == 0 ? "Nota off" : "Nota on";
                row.value = juce::String(value);
                break;
            case 0xa0:
                row.type = "Aftertouch";
                row.value = juce::String(value);
                break;
            case 0xb0:
                row.type = "CC";
                row.value = juce::String(value);
                break;
            case 0xc0:
                row.type = "Programa";
                row.value = juce::String(row.number);
                break;
            case 0xd0:
                row.type = "Pressao";
                row.value = juce::String(row.number);
                break;
            case 0xe0:
                row.type = "Pitch bend";
                row.value = juce::String((value << 7) | row.number);
                break;
            default:
                row.type = "MIDI";
                row.value = juce::String(value);
                break;
            }
        }
        rows_.push_back(std::move(row));
        if (rows_.size() > 200)
            rows_.pop_front();
    }

    const std::deque<Row> &rows() const noexcept { return rows_; }

  private:
    std::deque<Row> rows_;
};

} // namespace cartucho
