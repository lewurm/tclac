// Standalone checks for extended replies; never send anything to an AC.
#include "../components/tclac/tclac_diagnostics.h"

#include <cassert>

using namespace esphome::tclac;

static uint8_t xor_all(const uint8_t *frame, unsigned length) {
    uint8_t sum = 0;
    for (unsigned i = 0; i < length; ++i) sum ^= frame[i];
    return sum;
}

int main() {
    // AC-hack's 1.194875 example, including the final checksum.
    uint8_t frame[51] = {0xBB, 1, 0, 0x0A, 0x2D, 4, 0, 0x0C, 0x19, 1};
    frame[20] = 0x75;
    frame[21] = 0x48;
    frame[22] = 0x73;
    frame[23] = 4;
    frame[50] = 0xC7;
    assert(xor_all(frame, sizeof(frame)) == 0);
    assert(reply_size(frame) == sizeof(frame));
    const DiagnosticFrame report(frame);
    assert(report.has_sample());
    assert(report.energy_sample() == 1.194875);
    assert(report.report_ticks() == 1139);
    frame[11] = 0x12;
    frame[10] = 0x34;
    assert(report.energy_sample() == 123401.194875);
    frame[21] = 0x1A;
    assert(std::isnan(report.energy_sample()));
    frame[21] = 0xA1;
    assert(std::isnan(report.energy_sample()));

    // Pioneer WYT InverterRampUpResponses.sal: one interval, not a lifetime total.
    uint8_t sample[51] = {0xBB, 1, 0, 0x0A, 0x2D, 4, 0, 0x0C};
    sample[20] = 0x99;
    sample[21] = 0x12;
    sample[22] = 1;
    sample[50] = 0x1F;
    assert(xor_all(sample, sizeof(sample)) == 0);
    assert(DiagnosticFrame(sample).energy_sample() == 0.001299);
    assert(DiagnosticFrame(sample).report_ticks() == 1);
    sample[7] = 0x04;  // No statistics, even if stale bytes remain.
    assert(std::isnan(DiagnosticFrame(sample).energy_sample()));
    assert(std::isnan(DiagnosticFrame(sample).report_ticks()));
    sample[7] = 0x0C;
    sample[3] = 0x09;
    assert(reply_size(sample) == 51 && !DiagnosticFrame(sample).has_sample());
    sample[4] = 0x37;
    assert(reply_size(sample) == 0);  // STATUS size, wrong command
    sample[3] = 0x04;
    assert(reply_size(sample) == 61);
    sample[3] = 0x03;
    assert(reply_size(sample) == 61);
    sample[4] = 0x2D;
    assert(reply_size(sample) == 0);
    sample[3] = 0x0A;
    sample[1] = 0;
    sample[2] = 1;
    assert(reply_size(sample) == 0);  // Outgoing packet
}
