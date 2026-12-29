#ifndef TCPP_STDARG_H
#define TCPP_STDARG_H
struct TcppArgs {
    unsigned gp_offset, fp_offset;
    void *overflow_arg_area, *reg_save_area;
};
typedef TcppArgs va_list;
#define va_start(ap,last) __tcpp_va_start(&(ap))
#define va_end(ap) ((void)0)
#endif
