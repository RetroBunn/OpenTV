/*
 * What the German rules get wrong, put right (TVTTS_EXT_WORDS).
 *
 * The rules of 1995 cut a word into its parts, say each part, take the voice
 * from the ends and set the stress.  They are good rules, and they are left to
 * do their work.  This file steps in at four places:
 *
 *   before the word is cut      tv_de_cuts: cuts that the rules miss
 *   while an ending is tried    tv_de_ending: endings that are none
 *   when the sounds are there   tv_de_sounds: b, d and g, s and z, v, ch
 *   when the stress is there    tv_de_stress: foreign endings
 *
 * and none of it happens with the flag off.  docs/GERMAN.md has the measure of
 * it, against a pronouncing dictionary.
 */
#include "de_engine.h"

#if !defined(TV_HOOK_BUILD)

#include <string.h>

#define C_MORPH   0x07
#define C_FIRST   0x08
#define C_HALF    0x10
#define C_KNOWN   0x20
#define C_VOWEL   0x40

#define CELLS     (self->s1_cells)

int tv_de_ext_words = 0;

/* Does one of the words in `list`, which has spaces between them, stand at
 * the front of `s`?  A '$' in the list is the end of the word. */
static int fronts(const char *s, const char *list)
{
    while (*list != 0) {
        const char *p = s;

        while (*list != 0 && *list != ' ' && (*list == *p || (*list == '$' && *p == 0))) {
            if (*p != 0)
                p++;
            list++;
        }
        if (*list == 0 || *list == ' ')
            return 1;
        while (*list != 0 && *list != ' ')
            list++;
        while (*list == ' ')
            list++;
    }
    return 0;
}

/* Does one of them stand at the end of the first `n` of `s`?  A '$' here is
 * the beginning of the word. */
static int backs(const char *s, int32_t n, const char *list)
{
    while (*list != 0) {
        const char *e = list;
        int32_t k, m;

        while (*e != 0 && *e != ' ')
            e++;
        k = (int32_t)(e - list);
        m = *list == '$' ? k - 1 : k;
        if (*list == '$' ? m == n && memcmp(s, list + 1, (size_t)m) == 0
                         : m <= n && memcmp(s + n - m, list, (size_t)m) == 0)
            return 1;
        list = e;
        while (*list == ' ')
            list++;
    }
    return 0;
}

static int is_vowel(int c)
{
    return c != 0 && strchr("AEIOUY[\\]", c) != NULL;
}

static int has_vowel(const char *s, int32_t n)
{
    int32_t i;

    for (i = 0; i < n; i++)
        if (is_vowel(s[i]))
            return 1;
    return 0;
}

/* ---- where a word is cut --------------------------------------------------- */

/* The lists of 1995 cut after "Schi", "Ski" and "Pari" wherever they are, and
 * so "Schiff", "riskieren" and "reparieren" have a long i in two parts. */
int tv_de_cut_here(const Node *n, const Node *start, const Node *end)
{
    char s[64], r[64];
    int32_t k = 0, m = 0;
    const Node *p;

    for (p = n->next; p != NULL && p != end && m < 63; p = p->next)
        r[m++] = (char)p->value;
    r[m] = 0;
    for (p = n; p != NULL && p != start && k < 63; p = p->prev)
        k++;
    for (m = k - 1, p = n; m >= 0; m--, p = p->prev)
        s[m] = (char)p->value;
    if (r[0] == 0)
        return 1;
    if (backs(s, k, "SCHI SKI"))
        return fronts(r, "FAHR F[HR LAUF L[UF SPRING SPRUNG SPR]NG PISTE URLAUB LIFT GEBIET "
                         "KURS STOCK ST\\CK SCHUH LEHR HOSE H]TTE ORT SPORT TOUR HANG ANZUG "
                         "BRILLE GYMN REISE WELT WETT ABFAHRT LANG STAR ALP VERB");
    if (backs(s, k, "PARI VATI NAZI KOMBI PROFI JULI JUNI MUTTI TAXI RABBI"))
        return !fronts(r, "E K ST NG NIS A $ N$ T S$ NATION ND");
    if (backs(s, k, "KODA SOFA HANSA ROSA PASTA PROSA KASSA CHARTA EXTRA CHINA FLORA MENSA "
                    "SKALA THEMA FIRMA KLIMA DRAMA KOMA AROMA"))
        return !fronts(r, "T$ TI TISCH N$ NO NEN S$ LI LE LEN R$ RI RISCH ");
    return 1;
}

/* The beginnings of words after an s, where the two together are "scht" or
 * "schp": "Grundst\ck" was cut after the s, as if that were a genitive's. */
static const char g_after_s[] =
    "TAAT TADT TAHL TALL TAMM TAMP TAND TANGE TAPEL TARK TARR TARTE TATT TAUB TAUN TECHE TECHEN "
    "TECK TEG TEH TEIG TEIN TELLE TELLT TELLU TEMM TEMPEL TERBE TERN$ TERNE TEUE TIEG TIEL TIFT "
    "TIMM TIRN TOCK TOFF TO^ TOPF TOPP TRA^ TRAF TRAHL TREB TRECK TREIF TREIK TREIT TRENG TREU "
    "TRICH TRICK TROM TR\\M TROH TRUMPF TR]MPF TUBE TUDI TUDE TUF TUHL TUMM TUMPF TUND TURM TURZ "
    "T[DT T[ND T[NG T[RK T[TT T[UB T[LL T[MM T\\CK T\\R T\\^ T]CK T]HL T]RM T]RZ T]TZ "
    "PALT PANN PARG PARSAM PARER PECHT PECK PEIC PEISE PERR PIEG PIEL PIE^ PINN PITZ PLITT PORN "
    "PRACH PRECH PRENG PRICHT PRIE^ PRING PRUCH PRUDEL PRUNG PR[CH PR[NG PR]CH PR]H PR]NG PUREN "
    "PUR$ PUK P[H P[N P[T P]L P]R";
/* ... and after "en", where it was one n with a k or a g: "Wochenkarte" */
static const char g_after_en[] =
    "KAMM KAMMER KAMPF KANAL KANTE KARTE KARTO KASSE KASTEN KATALOG KATAST KAUF K[UF KELLER KENN "
    "KERN$ KETTE KIND KIRCHE KISTE KLANG KLASSE KLEID KLINI KNOPF KOCH KOHLE KOMM KON KOPF K\\PF "
    "KORB K\\RB KOST KRAFT KR[FT KRANK KREIS KREUZ KRIEG KRISE K]CHE KUGEL KUNDE KUNST K]NST KUR "
    "KULT KUCHE KUH K\\NIG KLUB KNECHT KR KLASSE KLEID KLEIN KLINI KLUB KLOPF KLANG KLAPP KLEB KN GANG G[NG GART G[RT GAST G[ST GEB GED GEF GEH GEL GEM "
    "GENOSS GER[ GERICHT GERECHT GES GET GEW GEIST GELD GLAS GL[S GLEICH GLEIS GLOCK GLIED GL]H GR GOLD GOTT GUT G]T GURT GABE GAS";

void tv_de_cuts(Engine *self)
{
    StageCtx *st = &self->stage_ctx[1];
    Node *end, *p, *at[64];
    char s[65];
    int32_t n = 0, i;

    if (st->d14 == NULL || st->d18 == NULL)
        return;
    end = st->d18->next;
    for (p = st->d14; p != NULL && p != end; p = p->next) {
        if (n >= 64)
            return;
        at[n] = p;
        s[n++] = (char)p->value;
    }
    s[n] = 0;
    /* the vowel of "holen" stays long in "holt" and "geholt" */
    for (i = n - 1; i >= 3 && i > n - 5; i--)
        if ((s[i] == 'T' || (s[i] == 'S' && s[i + 1] == 'T' && s[i + 2] == 0)) &&
            fronts(s + i, "ST$ T$ TE$ TEN$ TEST$ TET$ TES$ TER$ TEM$") &&
            backs(s, i, "HOL H\\R ST\\R $PLAN GEPLAN EPLAN $T\\N ERT\\N GET\\N BET\\N SP]R KL[R SCHM\\R "
                        "SCHON $MAL GEMAL BEMAL ERMAL $SCH[L GESCH[L $SPAR GESPAR ESPAR EPAAR OHN "
                        "KR\\N DR\\N H\\HN SCHN]R R]R $GAR GEGAR SCHW\\R SCH]R GESPUR SP]L B]GEL "
                        "F]L W]HL GEB[R H\\HL SCHWEL SCHWOR VERLOR GEBOR ERKOR SCHUL TROMPET "
                        "BLUT $SPUL GESPUL LEBEN KRAN $BUCH BESUCH VERSUCH GESUCH $SUCH ERSUCH "
                        "UNTERSUCH VERFLUCH $FLUCH GEFLUCH GEBUCH VERBUCH AUFSUCH AUSSUCH")) {
            if (s[i - 1] != '@')
                Engine_NodeAlloc(self, at[i], 0, 2, '@');
            break;
        }
    for (i = 2; i < n - 2; i++) {
        if (s[i - 1] == '@' || s[i + 1] == '@' || !has_vowel(s, i))
            continue;
        if (s[i] == 'S' && (s[i + 1] == 'T' || s[i + 1] == 'P')) {
            if (!is_vowel(s[i - 1]) && s[i - 1] != 'S' && s[i - 1] != '^' && fronts(s + i + 1, g_after_s) &&
                !(fronts(s + i, "STERN") && s[i - 1] == 'N') &&
                !(fronts(s + i, "STUR STEIN$") && backs(s, i, "EIN A")) &&
                !backs(s, i, "GE BE $AN $AUF $EIN $ER $ZU $ENT $VER $IN $UN"))
                Engine_NodeAlloc(self, at[i], 0, 2, '@');
        } else if ((s[i] == 'K' || s[i] == 'G') && i >= 4 && s[i - 1] == 'N' && s[i - 2] == 'E' &&
                   has_vowel(s, i - 2) && !backs(s, i - 2, "E I A GEL GED BED BESCH VERSCH VERS "
                   "ABL UML QU SPR EINR AUSR VERR EINH AUFH")) {
            if (fronts(s + i, g_after_en))
                Engine_NodeAlloc(self, at[i], 0, 2, '@');
        }
    }
}

/* ---- endings --------------------------------------------------------------- */

/*
 * An ending that the dictionary has, at `c` with `n` letters: may it be taken?
 * "-st" is not one after an s: "passt" was "pas-st", with a long vowel, for
 * the spelling of 1996 was not there yet.  And "-en" is not, after an i that
 * is the word's first vowel ("schien") or before the r of "-ieren".
 */
int tv_de_ending(Engine *self, const Cell *c, int32_t n, uint8_t kind)
{
    const Cell *q;

    if (c <= CELLS)
        return 1;
    if ((kind == 4 || kind == 6) && c->ch == 'S' && n >= 2 && c[1].ch == 'T' && c[-1].ch == 'S')
        return 0;
    if (kind == 4 && c->ch == 'E' && c[-1].ch == 'I') {
        if (n >= 2 && c[1].ch == 'R' && self->s1_end > c + 2)
            return 0;
        for (q = CELLS; q < c - 1; q++)
            if (q->fl & C_VOWEL)
                return 1;
        return 0;
    }
    return 1;
}

/* the letters from a cell on, to the end of the word */
static void letters(Engine *self, const Cell *c, char *s, int32_t n)
{
    for (; c < self->s1_end && n > 1; c++, n--)
        *s++ = (char)c->ch;
    *s = 0;
}

/* What the dictionary says of a beginning's stress.  "ab-" is marked as one
 * that never has it, where "an-", "auf-", "aus-" and the rest are marked as
 * ones that take it from the verb. */
uint8_t tv_de_prefix(Engine *self, Cell *c, int32_t n, uint8_t kind, uint8_t was)
{
    char s[12];

    if (kind != 5 || n != 2 || c->ch != 'A' || c[1].ch != 'B')
        return was;
    letters(self, c + 2, s, sizeof s);
    return fronts(s, "STRA STRU SOLUT SURD RUPT NORM SORB SORP SENT SENZ SZESS SZISS ERRAT DIZI "
                     "DUZ JEKT JUD LATIV LATION RASI ONN ITUR RAHAM ORI ORT AKUS DOM STIN SOND ERRI") ? was : 0x47;
}

/* ---- the sounds ------------------------------------------------------------ */

static Cell *sounding(Engine *self, Cell *c)
{
    for (c++; c < self->s1_end; c++)
        if (c->ph != 0)
            return c;
    return NULL;
}

static int free_part(const Cell *c)
{
    uint8_t k = c->fl & C_MORPH;

    return (c->fl & C_FIRST) && (k == 0 || k == 2);
}

static int says_vowel(const Cell *c)
{
    return c->ph != 0 && strchr("aAeEhWiIoOuUyYpC@dfgbwkv", c->ph) != NULL;
}

/* b, d and g: hard at the end of a part and before a consonant that does not
 * belong to them, soft before a vowel and in "regnen", "Handlung", "Adrian". */
static void hard_or_soft(Engine *self, Cell *c)
{
    static const char soft[] = "BDG", hard[] = "PTK";
    int32_t k = (int32_t)(strchr(soft, c->ch) - soft);
    Cell *n = sounding(self, c);
    char s[12];
    int is_soft = 0;

    if (c->ph != soft[k] && c->ph != hard[k])
        return;
    if ((c > CELLS && c[-1].ch == c->ch) || (c->fl & C_FIRST))
        return;
    if (c + 1 < self->s1_end && (c[1].ch == c->ch || c[1].ch == 'T'))
        return;
    if (n != NULL && !free_part(n)) {
        letters(self, n, s, sizeof s);
        if (says_vowel(n))
            is_soft = 1;
        else if ((n->ch == 'L' || n->ch == 'N' || n->ch == 'R') && n + 1 < self->s1_end)
            is_soft = !fronts(s, "LICH LEIN LOS LING NIS LEER LEB LAG LAND RICHT REICH");
        else
            is_soft = c->ch == 'G' && n->ch == 'M' && !(n->fl & C_FIRST);
    }
    if (is_soft) {
        c->ph = (uint8_t)soft[k];
        return;
    }
    if (c->ph == hard[k])
        return;
    /* only where nothing or a hard sound comes, or another word's beginning */
    if (n != NULL && !free_part(n) && strchr("PTKFSsxXcqQt", n->ph) == NULL &&
        n->ch != 'L' && n->ch != 'N')
        return;
    c->ph = (uint8_t)hard[k];
    if (c->ch == 'G' && c > CELLS + 1 && c[-1].ch == 'I' && c[-1].ph == 'I') {
        const Cell *q;

        for (q = CELLS; q < c - 1; q++)
            if (q->fl & C_VOWEL)
                c->ph = 'x';
    }
}

/* where v is f: the German words with it, which are few and very common */
static int v_is_f(const char *s, int front)
{
    if (fronts(s, "VERB$ VERBEN VERBAL$ VERBALE VERBALI VERSION VERSUS VERTIK VERONI VERAND VERIT VERIF VERNISS "
                  "VERSIERT VERSIERE VERA$ VERMONT VERNAL VERDI$ VERSAIL VERSAL VERSUM$ VERSUMS VERSAT VERS$ VOLT "
                  "VOLUM VOLONT VOLLEY VORAZ VERGIL$"))
        return 0;
    if (!front && fronts(s, "VIERE VIERT VIERS VIER$"))
        return fronts(s, "VIERTEL VIERTAUS VIERSTELL");
    return fronts(s, "VER VOR VOLL VOLK VOELL VOELK VIEL VIER VIEH VATER VAETER VOGEL VOEGEL "
                     "VOGT VECHT VEIG VON VETTER VEILCHEN VLIES VOLKS VIELL VATI VOEG");
}

void tv_de_sounds(Engine *self)
{
    Cell *c, *n;
    char s[20];

    /* "ab-" and "weg-" are short, and "der Weg" and what is made of it is not */
    c = CELLS;
    if (c->ch == 'A' && c->ph == 'a' && c[1].ch == 'B' && c + 2 < self->s1_end &&
        !(c[2].fl & C_VOWEL) && !(c[2].ch == 'R' && c[3].ch == 'A'))
        c->ph = 'A';
    if (self->s1_whole == 0) {
        letters(self, c, s, sizeof s);
        if (fronts(s, "WEG") && c[1].ph == 'e' && s[3] != 0 && !is_vowel(s[3]) &&
            !fronts(s + 3, "WEIS STREC RAND BESCHR BEGL S$ GAB BIEG KREU"))
            c[1].ph = 'E';
    }

    for (c = CELLS; c < self->s1_end; c++) {
        if (c->ph == 0)
            continue;
        switch (c->ch) {
        case 'B':
        case 'D':
        case 'G':
            hard_or_soft(self, c);
            break;
        case 'V':
            letters(self, c, s, sizeof s);
            if (c->ph == 'F' && c + 1 < self->s1_end &&
                (c[1].fl & C_VOWEL))
                if (!v_is_f(s, c == CELLS))
                    c->ph = 'V';
            break;
        case 'N':
            /* "Eingabe", "Dateneingang": never the sound of "singen" */
            if (c->ph == '~' && c > CELLS + 1 && c[-1].ch == 'I' && c[-2].ch == 'E' &&
                c + 1 < self->s1_end && c[1].ch == 'G') {
                c->ph = 'N';
                c[1].ph = 'G';
            }
            break;
        case 'S':
            letters(self, c, s, sizeof s);
            if (fronts(s, "SCHAFT") && c->ph == 'S') {  /* "Eigenschaftsseite" */
                c->ph = 's';
                c[1].ph = c[2].ph = 0;
                break;
            }
            /* one s between two vowels */
            n = sounding(self, c);
            if (c->ph == 'S' && c > CELLS && n == c + 1 && says_vowel(n) && !free_part(n) &&
                strchr("aehiouypdfg", c[-1].ph != 0 ? c[-1].ph : c - 1 > CELLS ? c[-2].ph : ' ') != NULL &&
                (c[-1].fl & C_VOWEL) && !(c->fl & (C_HALF | C_FIRST)))
                c->ph = 'Z';
            break;
        case 'C':
            if (c + 2 >= self->s1_end || c[1].ch != 'H' || c == CELLS || (c->fl & C_FIRST))
                break;
            letters(self, c + 2, s, sizeof s);
            if (s[0] == 'S' && s[1] != 'C' && !fronts(s, "SAM")) {
                const Cell *q = c;
                char w[24];
                int32_t k = 0;

                while (q > CELLS && k < 6) {
                    q--;
                    k++;
                }
                letters(self, q, w, (int32_t)(c - q) + 3 + 1);
                k = (int32_t)strlen(w);
                if (s[1] == 'T' ? backs(w, k, "SECHS WACHS WAECHS WECHS WICHS")
                                : backs(w, k, "SECHS WACHS WAECHS WECHS WICHS FUCHS UECHS OCHS "
                                              "$ACHS DACHS LUCHS FLACHS LACHS SACHS DEICHS DRECHS "
                                              "DECHS $ECHS AECHS HECHS WEICHS ERACHS HACHS")) {
                    c->ph = 'K';
                    c[1].ph = 0;
                    c[2].ph = 'S';
                } else if (c->ph == 'K') {
                    c->ph = strchr("AOU", c[-1].ch) != NULL &&
                            !(c - 1 > CELLS && c[-1].ch == 'U' && c[-2].ch == 'E') ? 'X' : 'x';
                }
            } else if (s[0] == 'T' && c->ph == 'K') {
                c->ph = strchr("AOU", c[-1].ch) != NULL &&
                        !(c - 1 > CELLS && c[-1].ch == 'U' && c[-2].ch == 'E') ? 'X' : 'x';
            } else if (c->ph == 'x' && fronts(s, "OR$ ORE$ ORS$ RIST ARAKTER RON ROM OLE")) {
                c->ph = 'K';
            }
            break;
        default:
            break;
        }
    }
}

/*
 * Two endings that take the stress and did not always get it: "-ieren" with
 * all that a verb puts after it, and "-isch", which wants it on the vowel
 * before.  Not over a beginning that has the stress for good ("abmarschieren"),
 * nor across more than one part of a compound.
 */
void tv_de_stress(Engine *self)
{
    static const char ends[] = "$ T$ TE$ TEN$ TES$ TEM$ TER$ ST$ TEST$ TET$ E$ ES$ EN$ END UNG "
                               "BAR TERE TEST";
    static const char ends2[] = "$ E$ ES$ EN$ EM$ ER$ ERE STE STEN KEIT ERW";
    char s[16];
    Cell *c, *cur = NULL, *to = NULL;
    int32_t parts = 0;

    for (c = CELLS; c < self->s1_end; c++)
        if (c->st == 1 && says_vowel(c)) {
            cur = c;
            break;
        }
    if (cur == NULL)
        return;
    letters(self, CELLS, s, sizeof s);
    if (fronts(s, "DURCHGE") && cur > CELLS + 5) {
        /* a verb that comes apart, or it would have no "ge" */
        for (c = CELLS; c < cur; c++)
            if (says_vowel(c)) {
                cur->st = 2;
                c->st = 1;
                break;
            }
        return;
    }
    if ((CELLS->fl & C_MORPH) == 2 &&
        fronts(s, "AB AN AUF AUS EIN BEI MIT NACH VOR ZU WEG HER HIN UM DURCH LOS FORT FEST UEBER "
                  "UNTER WIEDER WEITER DA UN NIEDER GROSS HOCH NEBEN GEGEN"))
        return;
    /* and words that are put before a whole one like it */
    letters(self, CELLS, s, sizeof s);
    if (fronts(s, "NORD OSTD OSTE OSTP OSTS SUED WESTD WESTE WESTP WESTS MITTEL ALTS ALTJ ALTG ALTD "
                  "ALTE ALTK ALTF ALTH ALTN NEUM NEUG NEUH NEUD JUNG FRUEH SPAET INNEN INNER MISS "
                  "FACHS DEUTSCH ACHSEN GRUPPEN WISSENSCHAFT NETZ FAHR SPITZ HERUM HERAUS HINAUS "
                  "HEREIN GEN BENUTZER SELBST ZWEIT ZWISCHEN MEHR WEHR GERICHTS SCHLEIM STAATS "
                  "WELT KOPF HERZ IRLAEND THAIL RUSSL SEEM LITAU PALAU NIEDERS HALB VOLL "
                  "KUNST MUSIK LEBENS GEISTES"))
        return;
    for (c = cur + 1; c + 2 < self->s1_end; c++) {
        if (c->ch != 'I' || !(c->fl & C_VOWEL) || (c[-1].fl & C_VOWEL && c[-1].ch == 'E'))
            continue;
        letters(self, c + 1, s, sizeof s);
        if (s[0] == 'E' && s[1] == 'R' && fronts(s + 2, ends)) {
            /* "Spanier" has two vowels there, and none of the endings */
            if (s[2] != 0 && c->ph == 'i' &&
                !(free_part(c - 1) && (c[-1].ch == 'T' || c[-1].ch == 'B') &&
                  fronts(s + 2, "E$ ES$") && !(c[-2].fl & C_VOWEL)))
                to = c;
        } else if (memcmp(s, "SCH", 3) == 0 && fronts(s + 3, ends2) && !free_part(c) &&
                   !(c[-1].fl & C_VOWEL && c[-1].ch == 'E')) {
            for (to = c - 1; to > cur && !says_vowel(to); to--)
                ;
            /* "malerisch", and "Tisch" at the end of a compound */
            if (to->ph == '@' || (free_part(c - 1) && strchr("TFMW", c[-1].ch) != NULL))
                to = NULL;
        }
    }
    if (to == NULL || to <= cur)
        return;
    for (c = cur + 1; c <= to; c++)
        if (free_part(c))
            parts++;
    if (parts > 1)
        return;
    cur->st = 0;
    to->st = 1;
}

#endif
