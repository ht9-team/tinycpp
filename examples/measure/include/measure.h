#pragma once
#include <cstdarg>

enum class Channel : unsigned char { primary = 251, backup = 252 };
enum Reading { invalid = -1, valid = 4294967296UL };
Reading read_samples(std::va_list args);
int classify(Reading value);
int classify(int value);

// The constructor body lives in the archive. The client initializes
// the derived field only after construction of the base subobject.
struct Origin {
    int value;
    explicit Origin(int n, int bias = 1);
    explicit Origin(long n);
};
// Query the archive type without linking or calling a factory.
Origin sample_origin();
struct Measured : decltype(sample_origin()) {
    explicit Measured(int n) : decltype(sample_origin())(n, 2) {}
    int read() const;
};
struct SampleWindow : Origin {
    using Origin::Origin;
    int end = value + 1;
};

struct Lower : virtual Origin {
    using Origin::Origin;
    int low = value - 1;
};
struct Upper : virtual Origin {
    using Origin::Origin;
    int high = value + 1;
};
struct SharedWindow : Lower, Upper { using Lower::Lower, Upper::Upper; };

// The archive owns the explicit int instances. Other types are instantiated by the caller.
struct Threshold {
    int limit;
    template<class T> static int normalize(T n) { return n * 2; }
    template<class T> int normalize(T *p) const { return limit + *p; }
    template<class T> bool above(T value) const { return value > limit; }
    template<class T> bool above(T *value) const { return value && *value > limit; }
};
extern template bool Threshold::above<int>(int) const;
extern template bool Threshold::above<int>(int *) const;
extern template int Threshold::normalize<int>(int);
extern template int Threshold::normalize<int>(int *) const;
struct Monitor : Threshold { using Threshold::normalize; };

template<class T> struct Range {
    T limit;
    template<class U> bool allows(U value) const;
};
extern template bool Range<int>::allows<long>(long) const;

template<class T> struct Raw { T value; };
template<class T> struct Scaled { T value; T factor; };
template<class T, template<class> class Source>
int adjusted(const Source<T> &reading);
extern template int adjusted<int, Raw>(const Raw<int> &);
extern template int adjusted<int, Scaled>(const Scaled<int> &);

template<class T> struct RunningSum {
    static T value;
    static T append(T delta) { return value += delta; }
};
extern template struct RunningSum<int>;

// Only declarations are installed. The archive provides the lifetime
// functions and the ref-qualified call operator for this specialization.
template<class T> class Interval {
    T start;
    T *destination;
public:
    Interval(T, T *);
    ~Interval();
    T operator()(T) const &;
};
extern template class Interval<int>;

template<class T> struct Calibration {
    T (*apply)(T);
    Calibration();
};
extern template struct Calibration<int>;

// The second argument has the same value but a different deduced type.
// Both definitions must survive archive extraction and linking.
template<int Offset, auto Scale, auto... Readings>
long weighted(long input);
extern template long weighted<2, 4, 8, 12>(long);
extern template long weighted<2, 4L, 8, 12>(long);

template<class T> struct Adjustment {
    T offset;
    static T convert(int);
    T convert(long) const;
};
extern template struct Adjustment<int>;
struct Meter : Adjustment<int> { using Adjustment<int>::convert; };

template<class T> T visit_sample(T base, T input);
extern template int visit_sample<int>(int, int);

// The archive provides the int instance. Both parameter names change
// in the definition, including the one in the return expression.
template<class T> auto reading_value(const T &sample) -> decltype(sample.value);
extern template int reading_value<Raw<int>>(const Raw<int> &);
