/* linked into every C++ .visl instead of the big C++ exception library: plugins are built without exceptions, so an
 * exception from the C++ library itself ends in abort */
extern void abort(void);
#define STOP(n)                                                                                                        \
    __attribute__((noreturn)) void n(void) {                                                                           \
        abort();                                                                                                       \
    }
STOP(__cxa_throw)
STOP(__cxa_rethrow) STOP(__cxa_begin_catch) STOP(__cxa_end_catch) STOP(__cxa_allocate_exception)
    STOP(__cxa_free_exception) STOP(__gxx_personality_v0) STOP(_Unwind_Resume) STOP(_ZSt9terminatev)
        STOP(__clang_call_terminate_) STOP(_ZNSt3__122__libcpp_verbose_abortEPKcz) STOP(_ZNSt11logic_errorC2EPKc)
            STOP(_ZNSt13runtime_errorC2EPKc) STOP(_ZNSt12length_errorD1Ev) STOP(_ZNSt12out_of_rangeD1Ev)
                STOP(_ZNSt16invalid_argumentD1Ev) STOP(_ZNSt20bad_array_new_lengthC1Ev)
                    STOP(_ZNSt20bad_array_new_lengthD1Ev) STOP(_ZNSt9bad_allocC1Ev)
                        STOP(_ZNSt9bad_allocD1Ev) void *_ZTISt12length_error[4],
    *_ZTISt12out_of_range[4], *_ZTISt16invalid_argument[4], *_ZTISt20bad_array_new_length[4], *_ZTISt9bad_alloc[4],
    *_ZTVSt12length_error[8], *_ZTVSt12out_of_range[8], *_ZTVSt16invalid_argument[8];
