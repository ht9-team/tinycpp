// Compare direct conversion with the explicit underlying-type step.
// Separate exit bits identify the two nonzero probes independently.
enum class Switch : bool { off, on };
Switch convert(int n) { return static_cast<Switch>(n); }
int main() {
    if (convert(0) != Switch::off || convert(1) != Switch::on) return 4;
    int high = convert(256) != Switch::on;
    int negative = convert(-2) != Switch::on;
    return high + 2 * negative;
}
