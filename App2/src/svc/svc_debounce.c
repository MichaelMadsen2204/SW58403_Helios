/*
 * svc_debounce.c — generisk tidsbaseret debouncer (se svc_debounce.h, #8).
 *
 * D333 U12 svc_debounce 1:1 (#371) bortset fra separat N for hver flanke. Ingen hardware, ingen
 * tid, ingen statisk tilstand — alt ligger i instansen, så flere indgange deler koden uden at
 * dele data.
 */
#include "svc_debounce.h"

/* Wrap-sikker: sandt når mindst durMs er gået fra sinceMs til nowMs. */
static bool Elapsed(uint32_t nowMs, uint32_t sinceMs, uint32_t durMs)
{
    return (uint32_t)(nowMs - sinceMs) >= durMs;
}

/* Flanke-filter: er overgangen til newLevel en af de ønskede retninger? */
static bool IsWantedEdge(SvcDebounce_Edges_t edges, bool newLevel)
{
    switch (edges)
    {
        case SVCDEBOUNCE_EDGE_RISING:  return newLevel;
        case SVCDEBOUNCE_EDGE_FALLING: return !newLevel;
        case SVCDEBOUNCE_EDGE_BOTH:    return true;
        default:                       return false;
    }
}

void SvcDebounce_Init(SvcDebounce_t *d, uint32_t riseMs, uint32_t fallMs,
                      SvcDebounce_Edges_t edges, bool initialLevel, uint32_t nowMs)
{
    d->riseMs         = riseMs;
    d->fallMs         = fallMs;
    d->edges          = edges;
    d->stableLevel    = initialLevel;   /* startniveau uden hændelse */
    d->pending        = false;
    d->pendingSinceMs = nowMs;
}

SvcDebounce_Event_t SvcDebounce_Update(SvcDebounce_t *d, bool level, uint32_t nowMs)
{
    if (level == d->stableLevel)
    {
        d->pending = false;             /* tilbage på det stabile niveau: puls < N forkastes */
        return SVCDEBOUNCE_NONE;
    }

    if (!d->pending)
    {
        d->pending        = true;       /* første afvigende sample: start målingen */
        d->pendingSinceMs = nowMs;
    }

    uint32_t stableMs = level ? d->riseMs : d->fallMs;
    if (!Elapsed(nowMs, d->pendingSinceMs, stableMs))
    {
        return SVCDEBOUNCE_NONE;
    }

    /* Nyt niveau stabilt i >= N ms. Niveauet følger altid; kun ønskede flanker rapporteres. */
    d->stableLevel = level;
    d->pending     = false;

    if (!IsWantedEdge(d->edges, level))
    {
        return SVCDEBOUNCE_NONE;
    }
    return level ? SVCDEBOUNCE_RISING : SVCDEBOUNCE_FALLING;
}

bool SvcDebounce_GetLevel(const SvcDebounce_t *d)
{
    return d->stableLevel;
}
