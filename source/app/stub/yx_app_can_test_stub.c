/**
 * @file  source/app/stub/yx_app_can_test_stub.c
 * @brief CAN driver test entry — runs all 7 test cases via BE_CAN_RunTest()
 */
#include "hal_include.h"
#include "BE_can_test.h"

void YX_APP_CAN_TestInit(void)
{
    printf("\r\n[CAN] === Starting CAN Driver Tests ===\r\n");

    BE_CAN_RunTest();

    printf("\r\n[CAN] === All tests complete ===\r\n");
}
