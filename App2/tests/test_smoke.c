/*
 * test_smoke.c — rygtest af testvognen (#6, efter D333 test_smoke.c @ fe1787d).
 *
 * Triviel altid-grøn test. Formål: bevise hele kæden ende-til-ende — kildekode -> gcc ->
 * link mod Unity -> kør -> ctest grøn. Indeholder ingen produktionslogik og må aldrig fjernes
 * (vagthund for build-systemet).
 *
 * Rød-beviset: bygget med -DHELIOS_SMOKE_FORCE_RED=ON (run_tests.ps1 -ProveRed) fejler testen
 * med vilje, så det kan ses, at en rød test giver exit != 0 hele vejen op.
 */
#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

/* Beviser at Unity er linket og at en assertion evalueres som forventet. */
void test_Smoke_PipelineIsGreen(void)
{
    TEST_ASSERT_TRUE(1);
    TEST_ASSERT_EQUAL_INT(42, 40 + 2);
}

#ifdef SMOKE_FORCE_RED
/* Kun i rød-beviset: en test der skal fejle. */
void test_Smoke_ForcedRedFails(void)
{
    TEST_FAIL_MESSAGE("SMOKE_FORCE_RED: bevidst rød test (rød-beviset, #6)");
}
#endif

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_Smoke_PipelineIsGreen);
#ifdef SMOKE_FORCE_RED
    RUN_TEST(test_Smoke_ForcedRedFails);
#endif
    return UNITY_END();
}
