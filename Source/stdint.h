
#ifndef _STDINT
#define _STDINT

    #ifndef int8_t
        #define int8_t  int8
    #endif
    #ifndef int16_t
        #define int16_t int16
    #endif
    #ifndef int32_t
        #define int32_t int32
    #endif
    #ifndef int64_t
        #define int64_t int64
    #endif
    #ifndef uint8_t
        #define uint8_t  uint8
    #endif
    #ifndef uint16_t
        #define uint16_t uint16
    #endif
    #ifndef uint32_t
        #define uint32_t uint32
    #endif


    /*
     * int is 16 bit on the 8051: unsigned and 32-bit constants need their
     * suffixes, otherwise expressions like UINT16_C(2300) * 16 overflow a
     * signed int (this broke bme280_cal_meas_delay).
     */
    #define S8_C(x)  x
    #define U8_C(x)  x##U
    #define S16_C(x) x
    #define U16_C(x) x##U
    #define S32_C(x) x##L
    #define U32_C(x) x##UL
    #define S64_C(x) x // 64-bit compensation is not used (BME280_32BIT_ENABLE)
    #define U64_C(x) x

#endif
