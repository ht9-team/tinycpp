#include <measure.h>

// This archive member deliberately exports only weak template definitions.
template bool Threshold::above<int>(int) const;
template bool Threshold::above<int>(int *) const;
template int Threshold::normalize<int>(int);
template int Threshold::normalize<int>(int *) const;

template<class A> template<class B>
bool Range<A>::allows(B value) const { return value <= limit; }
template bool Range<int>::allows<long>(long) const;

template<class V, template<class> class Input>
int adjusted(const Input<V> &reading) {
    if constexpr (sizeof(Input<V>) == sizeof(V)) return reading.value;
    else return reading.value * reading.factor;
}
template int adjusted<int, Raw>(const Raw<int> &);
template int adjusted<int, Scaled>(const Scaled<int> &);

template<class T> T RunningSum<T>::value = 0;
template struct RunningSum<int>;

template<class U> Interval<U>::Interval(U begin, U *out) : start(begin), destination(out) {}
template<class U> Interval<U>::~Interval() { *destination = start; }
template<class U> U Interval<U>::operator()(U end) const & { return end - start; }
template class Interval<int>;

template<class U> Calibration<U>::Calibration() : apply([](U x) { return x + 2; }) {}
template struct Calibration<int>;

template<int Start, auto Factor, auto... Samples>
long weighted(long input) {
    return Start + Factor * input + (0L + ... + Samples) + sizeof(Factor);
}
template long weighted<2, 4, 8, 12>(long);
template long weighted<2, 4L, 8, 12>(long);

template<class T> T Adjustment<T>::convert(int n) { return n * 2; }
template<class T> T Adjustment<T>::convert(long n) const { return offset + n; }
template struct Adjustment<int>;

// Only visit_sample<int> crosses the archive boundary. The closure types
// and their call operators are local to this translation unit.
template<class... F> struct VisitSample : F... { using F::operator()...; };
template<class T> T visit_sample(T base, T input) {
    auto add = [base](auto *p) { return base + *p; };
    auto fallback = [](auto) { return -1; };
    VisitSample<decltype(add), decltype(fallback)> visit{add, fallback};
    return visit(&input);
}
template int visit_sample<int>(int, int);

template<class U> auto reading_value(const U &input) -> decltype(input.value) {
    return input.value;
}
template int reading_value<Raw<int>>(const Raw<int> &);
