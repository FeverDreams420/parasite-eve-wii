/* Shared by the byte order tests. Every value checked is the same number on
 * little- and big-endian hosts. */
#ifndef CHECK_H
#define CHECK_H
#include <stdio.h>

extern int g_Checks, g_Failures;
#define CHECK(actual, expected)                                                 \
    do {                                                                        \
        unsigned check_a = (unsigned)(actual), check_e = (unsigned)(expected);  \
        ++g_Checks;                                                             \
        if (check_a != check_e) {                                               \
            ++g_Failures;                                                       \
            printf("%s:%d: %s = %08X, expected %08X\n", __FILE__, __LINE__,     \
                   #actual, check_a, check_e);                                  \
        }                                                                       \
    } while (0)

/* What PsyZ handed to the renderer: one line of words per command. */
#define LOG_MAX 512
extern unsigned g_Log[LOG_MAX];
extern int g_LogCount;
void Log_Submit(void *ordering_table); /* clears the log, then draws */
void Log_Check(const char *what, int line, const unsigned *expected, int count);
#define CHECK_LOG(...)                                                          \
    do {                                                                        \
        static const unsigned check_words[] = {__VA_ARGS__};                    \
        Log_Check(__FILE__, __LINE__, check_words,                              \
                  (int)(sizeof(check_words) / sizeof(*check_words)));           \
    } while (0)
enum { LOG_CLEAR = 0xC0000001, LOG_MOVE, LOG_TEXPAGE, LOG_AREA_START,
       LOG_AREA_END, LOG_OFFSET, LOG_WINDOW, LOG_MASK };
void Test_Game(void);
void Test_Gte(void);
void Test_Effects(void);
void Test_Positions(void);
void Test_Battle(void);
void Test_Rooms(void);
void Test_Models(void);
void Test_Pictures(void);
void Test_Resident(void);
void Test_Save(void);

/* Pictures sent to video memory: how many, and a sum of their places and bytes. */
extern int g_ImageCount;
extern unsigned g_ImageSum;
unsigned Image_Sum(unsigned sum, int x, int y, int w, int h, const void *pixels);
#endif
