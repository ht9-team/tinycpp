#ifndef TCPP_FLOAT_H
#define TCPP_FLOAT_H

// Read a significand as an exact unsigned ratio. Keeping only the final
// rounding step avoids double rounding decimal literals with an f suffix.
struct RealDigits {
    uint32_t words[192];
    int used;

    bool scale(unsigned factor, unsigned add) {
        uint64_t carry = add;
        for (int i = 0; i < used; ++i) {
            carry += (uint64_t)words[i] * factor;
            words[i] = (uint32_t)carry;
            carry >>= 32;
        }
        if (carry) {
            if (used == 192) return false;
            words[used++] = (uint32_t)carry;
        }
        return true;
    }

    int compare(const RealDigits *b) const {
        if (used != b->used) return used - b->used;
        for (int i = used - 1; i >= 0; --i)
            if (words[i] != b->words[i]) return words[i] > b->words[i] ? 1 : -1;
        return 0;
    }

    void subtract(const RealDigits *b) {
        uint64_t borrow = 0;
        for (int i = 0; i < used; ++i) {
            if (i < b->used) borrow += b->words[i];
            uint64_t rest = (uint64_t)words[i] - borrow;
            words[i] = (uint32_t)rest;
            borrow = rest >> 63;
        }
        while (used && !words[used - 1]) --used;
    }
};

static bool real_literal(Token token, bool hex, int64_t *bits, Type **type, bool spelling_only) {
    const char *p = token.text;
    size_t i = hex ? 2 : 0, end = token.length;
    bool single = p[end - 1] == 'f' || p[end - 1] == 'F';
    if (single) --end;
    *type = single ? &float_type : &double_type;
    RealDigits numerator = {}, denominator = {};
    denominator.scale(1, 1);
    bool point = false, digit = false, any = false;
    int fraction = 0;
    for (; i < end; ++i) {
        char c = p[i];
        if (c == '.') {
            if (point || (i && p[i - 1] == 39)) return false;
            point = true;
            digit = false;
            continue;
        }
        if (c == 39) {
            if (!digit) return false;
            digit = false;
            continue;
        }
        int d = c >= '0' && c <= '9' ? c - '0' :
                hex && c >= 'A' && c <= 'F' ? c - 'A' + 10 :
                hex && c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (d < 0) break;
        if (!spelling_only && !numerator.scale(hex ? 16 : 10, d)) return false;
        if (!spelling_only && point && ++fraction > 6000) return false;
        digit = true;
        any = true;
    }
    if (!any || p[i - 1] == 39) return false;
    int exponent = 0;
    if (i < end && (hex ? p[i] == 'p' || p[i] == 'P' : p[i] == 'e' || p[i] == 'E')) {
        ++i;
        bool negative = i < end && p[i] == '-';
        if (i < end && (negative || p[i] == '+')) ++i;
        digit = false;
        for (; i < end; ++i) {
            char c = p[i];
            if (c == 39 && digit) {
                digit = false;
                continue;
            }
            if (c < '0' || c > '9') return false;
            digit = true;
            if (exponent < 100000) exponent = exponent * 10 + c - '0';
        }
        if (!digit) return false;
        if (negative) exponent = -exponent;
    } else if (hex || !point || i != end) return false;
    *bits = 0;
    if (spelling_only || !numerator.used) return true;
    int power = exponent - fraction * (hex ? 4 : 1);
    int binary = power;
    if (!hex) {
        // 10^k = 2^k * 5^k. Keep the binary exponent outside the ratio.
        RealDigits *side = power < 0 ? &denominator : &numerator;
        int steps = power < 0 ? -power : power;
        while (steps--) if (!side->scale(5, 0)) return false;
    }
    while (numerator.compare(&denominator) >= 0) {
        if (!denominator.scale(2, 0)) return false;
        ++binary;
    }
    while (numerator.compare(&denominator) < 0) {
        if (!numerator.scale(2, 0)) return false;
        --binary;
    }
    int bias = single ? 127 : 1023;
    int width = single ? 23 : 52;
    int field = binary + bias - 1;
    int digits = width + 1;
    if (field < 0) {
        digits += field;
        field = 0;
    }
    if (digits < 0 || binary > bias) return false;
    uint64_t significand = 0;
    for (int k = 0; k < digits; ++k) {
        significand <<= 1;
        if (numerator.compare(&denominator) >= 0) {
            numerator.subtract(&denominator);
            ++significand;
        }
        if (!numerator.scale(2, 0)) return false;
    }
    int rounding = numerator.compare(&denominator);
    if (rounding > 0 || (!rounding && (significand & 1))) ++significand;
    uint64_t raw = ((uint64_t)field << width) + significand;
    if (!raw || (raw >> width) > (uint64_t)(2 * bias)) return false;
    *bits = (int64_t)raw;
    return true;
}

// Constant cells store the target representation, including signed zero.
// All supported hosts use binary32 and binary64. Copy bits without aliasing.
static double real_value(Type *t, int64_t raw) {
    if (t->kind == FLOAT_TYPE) {
        uint32_t bits = (uint32_t)raw;
        float value;
        memcpy(&value, &bits, 4);
        return value;
    }
    double value;
    memcpy(&value, &raw, 8);
    return value;
}

static bool real_bits(Type *t, double value, int64_t *out) {
    if (t->kind == FLOAT_TYPE) {
        float rounded = (float)value;
        uint32_t bits;
        memcpy(&bits, &rounded, 4);
        *out = bits;
        return (bits & 0x7f800000U) != 0x7f800000U;
    }
    memcpy(out, &value, 8);
    return ((uint64_t)*out & 0x7ff0000000000000ULL) != 0x7ff0000000000000ULL;
}

static bool real_cast(Type *from, Type *to, int64_t raw, int64_t *out) {
    from = representation(from);
    to = representation(to);
    if (from->kind >= VOID_TYPE || to->kind >= VOID_TYPE) return false;
    if (!floating(from)) {
        if (to->kind == FLOAT_TYPE) {
            float f = unsigned_integer(from) ? (float)(uint64_t)raw : (float)raw;
            return real_bits(to, f, out);
        }
        return real_bits(to, unsigned_integer(from) ? (double)(uint64_t)raw : (double)raw, out);
    }
    double v = real_value(from, raw);
    if (floating(to)) return real_bits(to, v, out);
    if (to->kind == BOOL_TYPE) {
        *out = v != 0;
        return true;
    }
    bool u = unsigned_integer(to) || to->kind == UCHAR_TYPE || to->kind == USHORT_TYPE;
    double limit = 1;
    for (int i = 0; i < 8 * to->size - !u; ++i) limit *= 2;
    if (v >= limit || (u ? v <= -1 : v < -limit && (to->size == 8 || v <= -limit - 1)))
        return false;
    *out = u ? (int64_t)(uint64_t)v : (int64_t)v;
    return true;
}

static bool real_binary(Kind kind, Type *type, int64_t a, int64_t b, int64_t *out) {
    double x = real_value(type, a), y = real_value(type, b);
    switch (kind) {
    case LT: *out = x < y; return true;
    case LE: *out = x <= y; return true;
    case GT: *out = x > y; return true;
    case GE: *out = x >= y; return true;
    case EQ: *out = x == y; return true;
    case NE: *out = x != y; return true;
    case ADD: return real_bits(type, x + y, out);
    case SUB: return real_bits(type, x - y, out);
    case MUL: return real_bits(type, x * y, out);
    case DIVIDE: return y != 0 && real_bits(type, x / y, out);
    default: return false;
    }
}

#endif
