// Standalone checks for extended replies; never send anything to an AC.
#include "../components/tclac/tclac_diagnostics.h"

#include <cassert>

using namespace esphome::tclac;

static uint8_t xor_all(const uint8_t *frame, unsigned length) {
    uint8_t sum = 0;
    for (unsigned i = 0; i < length; ++i) sum ^= frame[i];
    return sum;
}

static void test_probe() {
    DiagnosticProbe probe;
    assert(xor_all(probe.ENERGY_QUERY, sizeof(probe.ENERGY_QUERY)) == 0);
    assert(probe.ENERGY_QUERY[7] == 0);  // Never send the clearing flag.
    assert(xor_all(probe.EXTRA_QUERY, sizeof(probe.EXTRA_QUERY)) == 0);
    probe.poll_sent(10);
    probe.received(4, true, 110);
    assert(!probe.active() && probe.due(400) == 0);  // Passive by default.
    probe.request();
    probe.poll_sent(1000);
    probe.received(4, true, 1200);
    assert(probe.due(1379) == 0);
    assert(probe.due(1380) == 0x0A);
    assert(probe.due(1400) == 0);
    probe.received(0x0A, true, 1600);
    assert(probe.due(1789) == 0 && probe.due(1790) == 0x09);
    assert(!probe.active() && probe.due(2200) == 0);

    probe.request();
    probe.poll_sent(3000);
    probe.received(3, true, 3200);  // Writes are not polls.
    assert(probe.due(3400) == 0);
    probe.request();
    probe.poll_sent(4000);
    probe.received(4, true, 4200);
    probe.cancel();  // A control write or corrupt reply preempts the query.
    assert(probe.due(4400) == 0);
    probe.request();
    probe.poll_sent(5000);
    probe.received(4, true, 5200);
    assert(probe.due(5400) == 0x0A && probe.due(6400) == 0);
    probe.received(0x0A, true, 6500);  // Late reply must not send 09.
    assert(probe.due(6700) == 0);
    probe.request();
    probe.poll_sent(UINT32_MAX - 200);
    probe.received(4, false, UINT32_MAX - 100);
    assert(probe.due(79) == 0x0A);
    probe.received(0x0A, false, 200);
    assert(!probe.active() && probe.due(400) == 0);  // No 09 sensor configured.
}

int main() {
    test_probe();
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
