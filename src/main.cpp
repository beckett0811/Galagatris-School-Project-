/*******************************************************************************
 * GALAGATRIS  -  a 2-player Galaga x Tetris battle, written with raylib (C++17)
 *
 *   Player 1 = TETRIS  : drop blocks, clear lines, launch block missiles.
 *   Player 2 = SHIP    : dodge, shoot the blocks apart.
 *
 *   Modes: play as Tetris (CPU ship), play as Ship (CPU Tetris), or 2 players.
 *   Ship wins  : demolishes DEMOLISH_GOAL blocks, or the stack hits the ceiling.
 *   Tetris wins: the ship runs out of hull (SHIP_MAX_HP).
 *
 * Everything is drawn with plain rectangles/triangles - no assets needed.
 ******************************************************************************/

#include "raylib.h"
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------ tunables -------------------------------- */
#define SCREEN_W        960
#define SCREEN_H        720

#define COLS            10
#define ROWS            20
#define LANE_ROWS       2            /* bottom strip where the ship lives      */
#define CELL            32

#define SHIP_MAX_HP     5
#define DEMOLISH_GOAL   180           /* blocks the ship must shoot to win      */
#define MAX_CHARGES     3            /* missiles Tetris can bank               */
#define CHARGE_INTERVAL 5.0f         /* seconds for a free missile charge      */
#define SHIP_SPEED      340.0f
#define BULLET_SPEED    720.0f
#define FIRE_COOLDOWN   0.26f
#define LOCK_DELAY      0.40f

/* ------------------------------ layout ---------------------------------- */
#define FIELD_X         ((SCREEN_W - COLS * CELL) / 2)
#define FIELD_Y         8
#define FIELD_W         (COLS * CELL)
#define FIELD_H         (ROWS * CELL)
#define LANE_Y          (FIELD_Y + FIELD_H)
#define LANE_H          (LANE_ROWS * CELL)

#define MAX_CELLS       5
#define MAX_BULLETS     48
#define MAX_PARTICLES   512
#define MAX_STARS       90
#define NUM_SHAPES      16

/* ------------------------------ shapes ---------------------------------- */
typedef struct {
    int  n;
    int  x[MAX_CELLS];
    int  y[MAX_CELLS];
    bool rotates;
    int  weight;                     /* how often it shows up                  */
} ShapeDef;

/* 0-6 classic tetrominoes, 7-15 wild bonus shapes (1 to 5 cells) */
static const ShapeDef SHAPES[NUM_SHAPES] = {
    {4, {-1, 0, 1, 2},     {0, 0, 0, 0},     true,  10},   /* I        */
    {4, { 0, 1, 0, 1},     {0, 0, 1, 1},     false, 10},   /* O        */
    {4, {-1, 0, 1, 0},     {0, 0, 0, 1},     true,  10},   /* T        */
    {4, { 0, 1,-1, 0},     {0, 0, 1, 1},     true,  10},   /* S        */
    {4, {-1, 0, 0, 1},     {0, 0, 1, 1},     true,  10},   /* Z        */
    {4, {-1, 0, 1,-1},     {0, 0, 0, 1},     true,  10},   /* J        */
    {4, {-1, 0, 1, 1},     {0, 0, 0, 1},     true,  10},   /* L        */
    {1, { 0},              {0},              false,  2},   /* dot      */
    {2, { 0, 1},           {0, 0},           true,   4},   /* domino   */
    {3, { 0, 1, 0},        {0, 0, 1},        true,   5},   /* corner   */
    {5, { 0,-1, 1, 0, 0},  {0, 0, 0,-1, 1},  false,  3},   /* plus     */
    {5, {-1, 0, 1,-1, 1},  {0, 0, 0, 1, 1},  true,   3},   /* U        */
    {3, {-1, 0, 1},        {0, 0, 0},        true,   5},   /* bar-3    */
    {5, { 0, 1, 0, 1, 0},  {0, 0, 1, 1, 2},  true,   3},   /* P        */
    {5, { 0, 0, 0, 0, 1},  {0, 1, 2, 3, 3},  true,   2},   /* long L   */
    {5, { 0, 0, 1, 1, 2},  {0, 1, 1, 2, 2},  true,   2},   /* stairs   */
};

static const Color PALETTE[NUM_SHAPES] = {
    {  0, 228, 235, 255}, {253, 249,   0, 255}, {200, 122, 255, 255},
    {  0, 228,  48, 255}, {230,  41,  55, 255}, {  0, 121, 241, 255},
    {255, 161,   0, 255}, {235, 235, 235, 255}, {255, 109, 194, 255},
    {  0, 200, 170, 255}, {190, 255,  60, 255}, {255, 203,   0, 255},
    {140, 160, 255, 255}, {211, 176, 131, 255}, {255, 120,  80, 255},
    {120, 255, 200, 255},
};

/* ------------------------------ types ----------------------------------- */
typedef enum { SCREEN_TITLE, SCREEN_PLAY, SCREEN_PAUSE, SCREEN_OVER } GameScreen;
typedef enum { WIN_NONE, WIN_SHIP, WIN_TETRIS } Winner;

typedef struct {
    int   n;
    int   x[MAX_CELLS], y[MAX_CELLS];   /* cell offsets from (col,row)         */
    int   col, row;                     /* grid position                       */
    float fy;                           /* pixel Y (only used by missiles)     */
    int   shape;
    bool  rotates;
    bool  missile;
} Piece;

typedef struct { float x, y; bool on; } Bullet;
typedef struct { Vector2 p, v; float life, max, size; Color c; } Particle;
typedef struct { float x, y, speed; } Star;

/* ------------------------------ state ----------------------------------- */
static GameScreen screen = SCREEN_TITLE;
static Winner     winner = WIN_NONE;
static const char *winReason = "";

static int   grid[ROWS][COLS];          /* 0 = empty, else shape index + 1     */
static bool  cracked[ROWS][COLS];       /* locked blocks take 2 hits to destroy */
static Piece cur;
static int   nextShape;
static float fallTimer, lockTimer, missileSpeed;
static int   lockResets;

static float shipX, shipCool, shipInvuln;
static int   shipHp;
static Bullet bullets[MAX_BULLETS];

static int   charges, linesCleared, tetrisScore, destroyed;
static float chargeTimer;
static float elapsed, shake;

static Particle particles[MAX_PARTICLES];
static int      particleIdx;
static Star     stars[MAX_STARS];

/* ------------------------ game modes & CPU state ------------------------ */
enum Difficulty { DIFF_EASY, DIFF_NORMAL, DIFF_HARD };
static const char *DIFF_NAMES[3] = {"EASY", "NORMAL", "HARD"};

static int  menuSel    = 0;             /* 0 = play Tetris, 1 = play Ship, 2 = 2P */
static int  difficulty = DIFF_NORMAL;
static bool tetrisCpu  = false;
static bool shipCpu    = true;

/* how each difficulty behaves */
static const float AI_TETRIS_DELAY[3]  = {0.22f, 0.11f, 0.05f};  /* s per action   */
static const int   AI_MISSILE_CHANCE[3] = {35, 65, 95};          /* % per piece    */
static const float AI_REACTION[3]      = {0.45f, 0.28f, 0.12f};  /* ship dodge lag */
static const float AI_TOLERANCE[3]     = {18.0f, 10.0f, 6.0f};   /* ship aim, px   */
static const float AI_RETARGET[3]      = {0.80f, 0.40f, 0.20f};  /* s between aims */
static const int   AI_MISS_NOTICE[3]   = {50, 22, 5};            /* % chance the ship never sees a missile */

static int   pieceSerial = 0;           /* ++ every time a piece spawns        */
static int   aiPlanSerial = -1, aiPlanN = -1, aiRotLeft = 0, aiTargetCol = 0;
static float aiTimer = 0, aiAimTime = 0, aiMissileCool = 0;
static bool  aiAim = false;
static float shipVel = 0, aiRetarget = 0, aiTargetX = 0, aiDodgeTime = 0;
static bool  aiNoticed = true, aiPrevMissile = false;

struct TetrisInput { bool left = false, right = false, rotate = false,
                          soft = false, hard = false, missile = false; };
struct ShipInput   { float move = 0; bool fire = false; };

static bool TwoPlayer(void) { return !tetrisCpu && !shipCpu; }

/* ------------------------------ helpers --------------------------------- */
static float ShipY(void) { return LANE_Y + LANE_H / 2.0f + 2.0f; }

static void DrawTextCentered(const char *t, int cx, int y, int size, Color c)
{
    DrawText(t, cx - MeasureText(t, size) / 2, y, size, c);
}

static void DrawBlock(float x, float y, int size, Color c, float a)
{
    int ix = (int)x, iy = (int)y;
    int bevel = size / 8 < 2 ? 2 : size / 8;
    DrawRectangle(ix, iy, size, size, Fade(ColorBrightness(c, -0.40f), a));
    DrawRectangle(ix + 1, iy + 1, size - 2, size - 2, Fade(c, a));
    DrawRectangle(ix + 1, iy + 1, size - 2, bevel, Fade(ColorBrightness(c, 0.45f), a));
    DrawRectangle(ix + 1, iy + 1, bevel, size - 2, Fade(ColorBrightness(c, 0.25f), a));
}

static void Burst(float x, float y, Color c, int count, float speed)
{
    for (int i = 0; i < count; i++) {
        Particle *p = &particles[particleIdx++ % MAX_PARTICLES];
        float ang = GetRandomValue(0, 359) * DEG2RAD;
        float sp  = GetRandomValue(25, 100) / 100.0f * speed;
        p->p    = Vector2{x, y};
        p->v    = Vector2{cosf(ang) * sp, sinf(ang) * sp};
        p->max  = p->life = GetRandomValue(30, 70) / 100.0f;
        p->size = (float)GetRandomValue(2, 5);
        p->c    = c;
    }
}

static int PickShape(void)
{
    int total = 0;
    for (int i = 0; i < NUM_SHAPES; i++) total += SHAPES[i].weight;
    int r = GetRandomValue(0, total - 1);
    for (int i = 0; i < NUM_SHAPES; i++) {
        if (r < SHAPES[i].weight) return i;
        r -= SHAPES[i].weight;
    }
    return 0;
}

static Rectangle CellRect(const Piece *p, int i)
{
    float py = p->missile ? p->fy : (float)(p->row * CELL);
    return Rectangle{ (float)(FIELD_X + (p->col + p->x[i]) * CELL),
                        FIELD_Y + py + p->y[i] * CELL, CELL, CELL };
}

static bool Collides(const Piece *p, int col, int row)
{
    for (int i = 0; i < p->n; i++) {
        int cx = col + p->x[i], cy = row + p->y[i];
        if (cx < 0 || cx >= COLS || cy < 0 || cy >= ROWS) return true;
        if (grid[cy][cx]) return true;
    }
    return false;
}

static void EndGame(Winner w, const char *why)
{
    if (screen == SCREEN_OVER) return;
    screen = SCREEN_OVER;
    winner = w;
    winReason = why;
    shake = 0.6f;
}

/* ------------------------------ tetris side ----------------------------- */
static void SpawnPiece(void)
{
    const ShapeDef *s = &SHAPES[nextShape];
    cur.n = s->n;
    memcpy(cur.x, s->x, sizeof(int) * MAX_CELLS);
    memcpy(cur.y, s->y, sizeof(int) * MAX_CELLS);
    cur.shape   = nextShape;
    cur.rotates = s->rotates;
    cur.missile = false;
    cur.col     = COLS / 2 - 1;
    int miny = 0;
    for (int i = 0; i < cur.n; i++) if (cur.y[i] < miny) miny = cur.y[i];
    cur.row = -miny;
    cur.fy  = 0;

    pieceSerial++;
    nextShape  = PickShape();
    fallTimer  = lockTimer = 0;
    lockResets = 0;

    if (Collides(&cur, cur.col, cur.row))
        EndGame(WIN_SHIP, "The stack reached the ceiling!");
}

static void ResetLock(void)
{
    if (lockResets < 15) { lockTimer = 0; lockResets++; }
}

static bool TryMove(int dx)
{
    if (Collides(&cur, cur.col + dx, cur.row)) return false;
    cur.col += dx;
    ResetLock();
    return true;
}

/* Wall kicks left/right, and "floor kicks" that nudge the piece down when a
   rotation would poke through the ceiling. */
static bool TryRotate(void)
{
    if (!cur.rotates) return false;
    Piece t = cur;
    for (int i = 0; i < cur.n; i++) { t.x[i] = -cur.y[i]; t.y[i] = cur.x[i]; }
    static const int kicks[] = {0, -1, 1, -2, 2};
    for (int dy = 0; dy <= 2; dy++) {
        for (int k = 0; k < 5; k++) {
            if (!Collides(&t, cur.col + kicks[k], cur.row + dy)) {
                cur = t;
                cur.col += kicks[k];
                cur.row += dy;
                ResetLock();
                return true;
            }
        }
    }
    return false;
}

static int ClearLines(void)
{
    int lines = 0;
    for (int r = ROWS - 1; r >= 0; r--) {
        bool full = true;
        for (int c = 0; c < COLS; c++) if (!grid[r][c]) { full = false; break; }
        if (!full) continue;
        for (int c = 0; c < COLS; c++)
            Burst(FIELD_X + c * CELL + CELL / 2.0f, FIELD_Y + r * CELL + CELL / 2.0f,
                  PALETTE[grid[r][c] - 1], 4, 220);
        for (int rr = r; rr > 0; rr--) {
            memcpy(grid[rr], grid[rr - 1], sizeof(grid[0]));
            memcpy(cracked[rr], cracked[rr - 1], sizeof(cracked[0]));
        }
        memset(grid[0], 0, sizeof(grid[0]));
        memset(cracked[0], 0, sizeof(cracked[0]));
        lines++;
        r++;                                    /* re-check the shifted row */
    }
    return lines;
}

static void LockPiece(void)
{
    for (int i = 0; i < cur.n; i++) {
        int cx = cur.col + cur.x[i], cy = cur.row + cur.y[i];
        if (cx >= 0 && cx < COLS && cy >= 0 && cy < ROWS) { grid[cy][cx] = cur.shape + 1; cracked[cy][cx] = false; }
    }
    int lines = ClearLines();
    if (lines) {
        static const int pts[] = {0, 100, 300, 500, 800};
        charges      = charges + lines > MAX_CHARGES ? MAX_CHARGES : charges + lines;
        linesCleared += lines;
        tetrisScore  += pts[lines > 4 ? 4 : lines];
        shake = 0.15f;
    }
    SpawnPiece();
}

static void LaunchMissile(void)
{
    if (cur.missile || charges <= 0) return;
    charges--;
    cur.missile  = true;
    cur.fy       = (float)(cur.row * CELL);
    missileSpeed = 560.0f;
}

/* ------------------------------ ship side ------------------------------- */
static void FireBullet(void)
{
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (!bullets[i].on) {
            bullets[i] = Bullet{shipX, ShipY() - 18, true};
            return;
        }
    }
}

static void HurtShip(void)
{
    if (shipInvuln > 0) return;
    shipHp--;
    shipInvuln = 1.6f;
    shake = 0.45f;
    Burst(shipX, ShipY(), ORANGE, 30, 260);
    if (shipHp <= 0) {
        Burst(shipX, ShipY(), WHITE, 60, 360);
        EndGame(WIN_TETRIS, "The ship was crushed by a block missile!");
    }
}

static void RemoveCell(int i)
{
    cur.x[i] = cur.x[cur.n - 1];
    cur.y[i] = cur.y[cur.n - 1];
    cur.n--;
}

/* ------------------------------ input sources --------------------------- */
static bool PressedRep(int k) { return IsKeyPressed(k) || IsKeyPressedRepeat(k); }

/* In 1-player modes the human may use either key set. */
static TetrisInput HumanTetrisInput(void)
{
    TetrisInput in;
    bool alt = !TwoPlayer();
    in.left    = PressedRep(KEY_A) || (alt && PressedRep(KEY_LEFT));
    in.right   = PressedRep(KEY_D) || (alt && PressedRep(KEY_RIGHT));
    in.rotate  = IsKeyPressed(KEY_W) || (alt && IsKeyPressed(KEY_UP));
    in.soft    = IsKeyDown(KEY_S) || (alt && IsKeyDown(KEY_DOWN));
    in.hard    = IsKeyPressed(KEY_E) || (alt && IsKeyPressed(KEY_SPACE));
    in.missile = IsKeyPressed(KEY_Q) || (alt && IsKeyPressed(KEY_X));
    return in;
}

static ShipInput HumanShipInput(void)
{
    ShipInput in;
    bool alt = !TwoPlayer();
    if (IsKeyDown(KEY_LEFT)  || (alt && IsKeyDown(KEY_A))) in.move -= 1;
    if (IsKeyDown(KEY_RIGHT) || (alt && IsKeyDown(KEY_D))) in.move += 1;
    in.fire = IsKeyDown(KEY_UP) || IsKeyDown(KEY_RIGHT_SHIFT) ||
              (alt && (IsKeyDown(KEY_SPACE) || IsKeyDown(KEY_W)));
    return in;
}

/* ------------------------------ CPU: tetris ----------------------------- */
/* Score a placement: reward cleared lines, punish height, holes, bumpiness. */
static float EvaluatePlacement(const Piece &t, int col, int row)
{
    int g[ROWS][COLS];
    memcpy(g, grid, sizeof(g));
    for (int i = 0; i < t.n; i++) g[row + t.y[i]][col + t.x[i]] = 1;

    int lines = 0;
    for (int r = ROWS - 1; r >= 0; r--) {
        bool full = true;
        for (int c = 0; c < COLS; c++) if (!g[r][c]) { full = false; break; }
        if (!full) continue;
        for (int rr = r; rr > 0; rr--) memcpy(g[rr], g[rr - 1], sizeof(g[0]));
        memset(g[0], 0, sizeof(g[0]));
        lines++;
        r++;
    }

    int heights[COLS], holes = 0, agg = 0, bump = 0;
    for (int c = 0; c < COLS; c++) {
        int top = ROWS;
        for (int r = 0; r < ROWS; r++) if (g[r][c]) { top = r; break; }
        heights[c] = ROWS - top;
        agg += heights[c];
        for (int r = top + 1; r < ROWS; r++) if (!g[r][c]) holes++;
    }
    for (int c = 0; c < COLS - 1; c++) bump += abs(heights[c] - heights[c + 1]);

    return 1.2f * lines - 0.51f * agg - 0.36f * holes - 0.18f * bump;
}

/* Try every rotation x column, remember the best (and runners-up for EASY). */
static void PlanPlacement(void)
{
    struct Cand { float s; int rot, col; };
    Cand top[3] = {{-1e9f, 0, cur.col}, {-1e9f, 0, cur.col}, {-1e9f, 0, cur.col}};

    Piece t = cur;
    int rotations = cur.rotates ? 4 : 1;
    for (int rot = 0; rot < rotations; rot++) {
        if (rot > 0) {
            Piece n = t;
            for (int i = 0; i < t.n; i++) { n.x[i] = -t.y[i]; n.y[i] = t.x[i]; }
            t = n;
        }
        int miny = 0;
        for (int i = 0; i < t.n; i++) if (t.y[i] < miny) miny = t.y[i];

        for (int col = -3; col < COLS + 3; col++) {
            int row = -miny;
            if (Collides(&t, col, row)) continue;
            while (!Collides(&t, col, row + 1)) row++;
            Cand c = {EvaluatePlacement(t, col, row), rot, col};
            for (int k = 0; k < 3; k++) if (c.s > top[k].s) std::swap(c, top[k]);
        }
    }

    int pick = 0;
    if (difficulty == DIFF_EASY) {                 /* easy sometimes blunders */
        int r = GetRandomValue(0, 99);
        pick = r < 55 ? 0 : (r < 85 ? 1 : 2);
        if (top[pick].s < -1e8f) pick = 0;
    }
    aiRotLeft   = top[pick].rot;
    aiTargetCol = top[pick].col;
}

static TetrisInput CpuTetrisInput(float dt)
{
    TetrisInput in;
    if (cur.missile) { aiAim = false; return in; }

    if (aiPlanSerial != pieceSerial) {             /* a brand-new piece */
        aiPlanSerial = pieceSerial;
        aiPlanN      = -1;
        aiTimer      = 0.25f;                      /* "thinking" pause  */
        aiAimTime    = 1.6f;
        aiAim = charges > 0 && aiMissileCool <= 0 &&
                GetRandomValue(0, 99) < AI_MISSILE_CHANCE[difficulty];
    }
    if (aiPlanN != cur.n) { PlanPlacement(); aiPlanN = cur.n; }  /* re-plan if shot */

    aiMissileCool -= dt;
    aiTimer       -= dt;

    if (aiAim) {                                   /* line up a missile shot */
        aiAimTime -= dt;
        if (charges <= 0 || aiAimTime <= 0) {
            aiAim = false;
        } else {
            float lead = difficulty == DIFF_HARD ? shipVel * 0.35f : 0.0f;
            int want = (int)((shipX + lead - FIELD_X) / CELL);
            if (want < 0) want = 0;
            if (want > COLS - 1) want = COLS - 1;
            int minx = 99, maxx = -99;
            for (int i = 0; i < cur.n; i++) {
                if (cur.x[i] < minx) minx = cur.x[i];
                if (cur.x[i] > maxx) maxx = cur.x[i];
            }
            int centre = cur.col + (minx + maxx) / 2;
            if (centre == want) {
                in.missile = true;
                aiAim = false;
                aiMissileCool = 2.5f;
            } else if (aiTimer <= 0) {
                aiTimer = AI_TETRIS_DELAY[difficulty] * 0.6f;
                if (centre < want) in.right = true; else in.left = true;
            }
            return in;
        }
    }

    bool aligned = aiRotLeft == 0 && cur.col == aiTargetCol;
    if (aligned) {
        if (difficulty == DIFF_EASY) in.soft = true;           /* slow & gentle */
        else if (aiTimer <= 0) { in.hard = true; aiTimer = AI_TETRIS_DELAY[difficulty]; }
    } else if (aiTimer <= 0) {
        aiTimer = AI_TETRIS_DELAY[difficulty];
        if (aiRotLeft > 0)               { in.rotate = true; aiRotLeft--; }
        else if (cur.col < aiTargetCol)  in.right = true;
        else                             in.left = true;
    }
    return in;
}

/* ------------------------------ CPU: ship ------------------------------- */
static bool ColumnHasTarget(int c)
{
    if (c < 0 || c >= COLS) return false;
    for (int r = 0; r < ROWS; r++) if (grid[r][c]) return true;
    for (int i = 0; i < cur.n; i++) if (cur.col + cur.x[i] == c) return true;
    return false;
}

static ShipInput CpuShipInput(float dt)
{
    ShipInput in;
    const float minX = FIELD_X + 20.0f, maxX = FIELD_X + FIELD_W - 20.0f;
    bool dodging = false;

    /* 1) dodge missiles (after a reaction delay, and only if it notices them) */
    if (cur.missile && !aiPrevMissile)
        aiNoticed = GetRandomValue(0, 99) >= AI_MISS_NOTICE[difficulty];
    aiPrevMissile = cur.missile;

    if (cur.missile) {
        aiDodgeTime += dt;
        if (aiNoticed && aiDodgeTime >= AI_REACTION[difficulty]) {
            float bestX = shipX, bestScore = -1e9f;
            bool any = false;
            for (float x = minX; x <= maxX; x += 4.0f) {
                float d = 1e9f;
                for (int i = 0; i < cur.n; i++) {
                    Rectangle r = CellRect(&cur, i);
                    if (r.y > ShipY() + 11) continue;            /* already passed */
                    any = true;
                    d = fminf(d, fabsf(x - (r.x + CELL / 2.0f)));
                }
                bool safe = d >= CELL / 2.0f + 24.0f;
                float score = safe ? 1000.0f - fabsf(x - shipX) : d;
                if (score > bestScore) { bestScore = score; bestX = x; }
            }
            if (any) { aiTargetX = bestX; dodging = true; }
        }
    } else {
        aiDodgeTime = 0;
    }

    /* 2) otherwise pick a column to shoot: prefer ones that break nearly-full rows */
    if (!dodging) {
        aiRetarget -= dt;
        if (aiRetarget <= 0) {
            aiRetarget = AI_RETARGET[difficulty];
            int fill[ROWS] = {0};
            for (int r = 0; r < ROWS; r++)
                for (int c = 0; c < COLS; c++) if (grid[r][c]) fill[r]++;

            int bestC = -1;
            float bestS = -1e9f;
            for (int c = 0; c < COLS; c++) {
                int low = -1;                                    /* bullets hit the lowest cell first */
                for (int r = ROWS - 1; r >= 0; r--) if (grid[r][c]) { low = r; break; }
                if (low < 0) continue;
                float dist = fabsf(FIELD_X + c * CELL + CELL / 2.0f - shipX) / CELL;
                float s = fill[low] * 2.0f - dist * 0.6f;
                if (difficulty == DIFF_EASY) s += GetRandomValue(0, 40) / 10.0f;
                if (s > bestS) { bestS = s; bestC = c; }
            }
            if (bestC < 0 && cur.n > 0)                          /* empty board: shoot the piece */
                bestC = cur.col + cur.x[GetRandomValue(0, cur.n - 1)];
            if (bestC >= 0) aiTargetX = FIELD_X + bestC * CELL + CELL / 2.0f;
        }
    }

    if (aiTargetX < minX) aiTargetX = minX;
    if (aiTargetX > maxX) aiTargetX = maxX;

    float dx = aiTargetX - shipX;
    if (dt > 0) in.move = fmaxf(-1.0f, fminf(1.0f, dx / (SHIP_SPEED * dt)));

    int sc = (int)((shipX - FIELD_X) / CELL);
    bool aligned = fabsf(dx) < AI_TOLERANCE[difficulty];
    in.fire = ColumnHasTarget(sc) && (difficulty != DIFF_EASY || aligned || dodging);
    return in;
}

/* ------------------------------ game flow ------------------------------- */
static void ResetGame(void)
{
    memset(grid, 0, sizeof(grid));
    memset(cracked, 0, sizeof(cracked));
    memset(bullets, 0, sizeof(bullets));
    memset(particles, 0, sizeof(particles));
    charges = 1;                               /* a little head-start */
    chargeTimer = 0;
    linesCleared = tetrisScore = destroyed = 0;
    elapsed = shake = 0;
    shipX = FIELD_X + FIELD_W / 2.0f;
    shipHp = SHIP_MAX_HP;
    shipCool = shipInvuln = 0;
    winner = WIN_NONE;
    aiPlanSerial = -1; aiPlanN = -1; aiRotLeft = 0; aiAim = false;
    aiTimer = aiMissileCool = aiRetarget = aiDodgeTime = shipVel = 0;
    aiNoticed = true; aiPrevMissile = false;
    aiTargetX = shipX;
    nextShape = PickShape();
    SpawnPiece();
}

static void StartGame(void)
{
    tetrisCpu = (menuSel == 1);
    shipCpu   = (menuSel == 0);
    ResetGame();
    screen = SCREEN_PLAY;
}

static void UpdatePlay(float dt)
{
    elapsed += dt;

    /* missiles also recharge slowly over time, so Tetris always has a threat */
    if (charges < MAX_CHARGES) {
        chargeTimer += dt;
        if (chargeTimer >= CHARGE_INTERVAL) { chargeTimer = 0; charges++; }
    } else chargeTimer = 0;

    /* ----- gather input from a human or the CPU for each side ------------- */
    TetrisInput ti = tetrisCpu ? CpuTetrisInput(dt) : HumanTetrisInput();
    ShipInput   si = shipCpu   ? CpuShipInput(dt)   : HumanShipInput();

    /* ----- Tetris side ------------------------------------------------------ */
    if (!cur.missile) {
        /* if the CPU's move/rotate is blocked, make it re-plan from where it is */
        if (ti.left   && !TryMove(-1) && tetrisCpu) aiPlanN = -1;
        if (ti.right  && !TryMove(1)  && tetrisCpu) aiPlanN = -1;
        if (ti.rotate && !TryRotate() && tetrisCpu) aiPlanN = -1;
        if (ti.missile) LaunchMissile();

        if (!cur.missile) {
            if (ti.hard) {
                while (!Collides(&cur, cur.col, cur.row + 1)) cur.row++;
                LockPiece();
            } else {
                float interval = fmaxf(0.10f, 0.80f - elapsed * 0.004f);
                if (ti.soft) interval = fminf(interval, 0.04f);

                if (Collides(&cur, cur.col, cur.row + 1)) {
                    fallTimer = 0;
                    lockTimer += dt;
                    if (lockTimer >= LOCK_DELAY) LockPiece();
                } else {
                    lockTimer = 0;
                    fallTimer += dt;
                    while (fallTimer >= interval) {
                        fallTimer -= interval;
                        if (!Collides(&cur, cur.col, cur.row + 1)) cur.row++;
                    }
                }
            }
        }
    }
    if (screen != SCREEN_PLAY) return;

    /* ----- missile flight ------------------------------------------------- */
    if (cur.missile) {
        missileSpeed = fminf(1500.0f, missileSpeed + 2200.0f * dt);
        cur.fy += missileSpeed * dt;

        Rectangle shipRect = {shipX - 14, ShipY() - 11, 28, 22};
        int miny = 0;
        for (int i = 0; i < cur.n; i++) {
            if (cur.y[i] < miny) miny = cur.y[i];
            if (CheckCollisionRecs(CellRect(&cur, i), shipRect)) HurtShip();
            if (GetRandomValue(0, 3) == 0) {
                Rectangle r = CellRect(&cur, i);
                Burst(r.x + CELL / 2.0f, r.y + 4, PALETTE[cur.shape], 1, 60);
            }
        }
        if (screen != SCREEN_PLAY) return;
        if (cur.fy + miny * CELL > FIELD_H + LANE_H) SpawnPiece();
    }

    /* ----- Ship side -------------------------------------------------------- */
    float oldX = shipX;
    shipX += si.move * SHIP_SPEED * dt;
    if (shipX < FIELD_X + 20)           shipX = FIELD_X + 20;
    if (shipX > FIELD_X + FIELD_W - 20) shipX = FIELD_X + FIELD_W - 20;
    shipVel = (shipX - oldX) / dt;

    shipCool   -= dt;
    shipInvuln -= dt;
    if (si.fire && shipCool <= 0) {
        FireBullet();
        shipCool = FIRE_COOLDOWN;
    }

    /* ----- bullets -------------------------------------------------------- */
    for (int b = 0; b < MAX_BULLETS; b++) {
        Bullet *bl = &bullets[b];
        if (!bl->on) continue;
        bl->y -= BULLET_SPEED * dt;
        if (bl->y < FIELD_Y) { bl->on = false; continue; }

        Rectangle br = {bl->x - 2, bl->y - 8, 4, 16};
        bool hit = false;

        for (int i = 0; i < cur.n; i++) {            /* the falling piece */
            Rectangle cr = CellRect(&cur, i);
            if (CheckCollisionRecs(br, cr)) {
                Burst(cr.x + CELL / 2.0f, cr.y + CELL / 2.0f, PALETTE[cur.shape], 14, 240);
                RemoveCell(i);
                destroyed++;
                hit = true;
                if (cur.n == 0) SpawnPiece();
                break;
            }
        }
        if (!hit) {                                  /* the locked stack  */
            float tipY = bl->y - 8;
            int c = (int)((bl->x - FIELD_X) / CELL);
            int r = (int)((tipY - FIELD_Y) / CELL);
            if (tipY >= FIELD_Y && r < ROWS && c >= 0 && c < COLS && grid[r][c]) {
                float bx = FIELD_X + c * CELL + CELL / 2.0f, by = FIELD_Y + r * CELL + CELL / 2.0f;
                if (!cracked[r][c]) {                /* first hit: crack it */
                    cracked[r][c] = true;
                    Burst(bx, by, PALETTE[grid[r][c] - 1], 5, 150);
                } else {                             /* second hit: destroy */
                    Burst(bx, by, PALETTE[grid[r][c] - 1], 14, 240);
                    for (int rr = r; rr > 0; rr--) {      /* blocks above fall down one */
                        grid[rr][c]    = grid[rr - 1][c];
                        cracked[rr][c] = cracked[rr - 1][c];
                    }
                    grid[0][c] = 0;
                    cracked[0][c] = false;
                    destroyed++;
                }
                hit = true;
            }
        }
        if (hit) bl->on = false;
        if (screen != SCREEN_PLAY) return;
        if (destroyed >= DEMOLISH_GOAL) {
            EndGame(WIN_SHIP, "The stack was demolished!");
            return;
        }
    }
}

static void UpdateEffects(float dt)
{
    for (int i = 0; i < MAX_PARTICLES; i++) {
        Particle *p = &particles[i];
        if (p->life <= 0) continue;
        p->life -= dt;
        p->p.x += p->v.x * dt;
        p->p.y += p->v.y * dt;
        p->v.y += 300 * dt;
    }
    for (int i = 0; i < MAX_STARS; i++) {
        stars[i].y += stars[i].speed * dt;
        if (stars[i].y > SCREEN_H) { stars[i].y = 0; stars[i].x = (float)GetRandomValue(0, SCREEN_W); }
    }
    if (shake > 0) shake -= dt;
}

/* ------------------------------ drawing --------------------------------- */
static void DrawShip(void)
{
    if (shipInvuln > 0 && ((int)(shipInvuln * 14) % 2)) return;
    float x = shipX, y = ShipY();
    float flame = 8 + GetRandomValue(0, 6);
    DrawTriangle(Vector2{x - 6, y + 12}, Vector2{x + 6, y + 12}, Vector2{x, y + 12 + flame}, ORANGE);
    DrawTriangle(Vector2{x, y - 17}, Vector2{x - 20, y + 12}, Vector2{x + 20, y + 12}, Color{120, 200, 255, 255});
    DrawTriangle(Vector2{x, y - 17}, Vector2{x - 7, y + 12},  Vector2{x + 7, y + 12},  Color{230, 245, 255, 255});
    DrawRectangle((int)x - 24, (int)y + 4, 8, 10, Color{70, 130, 220, 255});
    DrawRectangle((int)x + 16, (int)y + 4, 8, 10, Color{70, 130, 220, 255});
    DrawCircle((int)x, (int)y, 4, Color{255, 80, 80, 255});
}

static void DrawMiniPiece(int shape, int cx, int cy, int size)
{
    const ShapeDef *s = &SHAPES[shape];
    int minx = 99, maxx = -99, miny = 99, maxy = -99;
    for (int i = 0; i < s->n; i++) {
        if (s->x[i] < minx) minx = s->x[i];
        if (s->x[i] > maxx) maxx = s->x[i];
        if (s->y[i] < miny) miny = s->y[i];
        if (s->y[i] > maxy) maxy = s->y[i];
    }
    int w = (maxx - minx + 1) * size, h = (maxy - miny + 1) * size;
    for (int i = 0; i < s->n; i++)
        DrawBlock((float)(cx - w / 2 + (s->x[i] - minx) * size),
                  (float)(cy - h / 2 + (s->y[i] - miny) * size), size, PALETTE[shape], 1.0f);
}

static void DrawField(void)
{
    /* well + lane */
    DrawRectangle(FIELD_X, FIELD_Y, FIELD_W, FIELD_H, Color{8, 10, 28, 215});
    DrawRectangle(FIELD_X, LANE_Y, FIELD_W, LANE_H, Color{20, 28, 60, 225});
    for (int c = 1; c < COLS; c++)
        DrawLine(FIELD_X + c * CELL, FIELD_Y, FIELD_X + c * CELL, FIELD_Y + FIELD_H, Color{255, 255, 255, 14});
    for (int r = 1; r < ROWS; r++)
        DrawLine(FIELD_X, FIELD_Y + r * CELL, FIELD_X + FIELD_W, FIELD_Y + r * CELL, Color{255, 255, 255, 14});

    /* missile danger lanes */
    if (cur.missile) {
        bool used[COLS] = {false};
        for (int i = 0; i < cur.n; i++) {
            int c = cur.col + cur.x[i];
            if (c >= 0 && c < COLS && !used[c]) {
                used[c] = true;
                float pulse = 0.25f + 0.2f * sinf((float)GetTime() * 20.0f);
                DrawRectangle(FIELD_X + c * CELL, LANE_Y, CELL, LANE_H, Fade(RED, pulse));
            }
        }
    }

    /* locked stack */
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++)
            if (grid[r][c])
            {
                float bx = (float)(FIELD_X + c * CELL), by = (float)(FIELD_Y + r * CELL);
                DrawBlock(bx, by, CELL, PALETTE[grid[r][c] - 1], 1.0f);
                if (cracked[r][c]) {
                    DrawRectangle((int)bx, (int)by, CELL, CELL, Color{0, 0, 0, 90});
                    DrawLineEx(Vector2{bx + 6, by + 4}, Vector2{bx + 16, by + 15}, 2, Color{0, 0, 0, 200});
                    DrawLineEx(Vector2{bx + 16, by + 15}, Vector2{bx + 11, by + 26}, 2, Color{0, 0, 0, 200});
                    DrawLineEx(Vector2{bx + 16, by + 15}, Vector2{bx + 27, by + 20}, 2, Color{0, 0, 0, 200});
                }
            }

    /* ghost */
    if (!cur.missile) {
        int gr = cur.row;
        while (!Collides(&cur, cur.col, gr + 1)) gr++;
        for (int i = 0; i < cur.n; i++)
            DrawRectangleLines(FIELD_X + (cur.col + cur.x[i]) * CELL + 1,
                               FIELD_Y + (gr + cur.y[i]) * CELL + 1, CELL - 2, CELL - 2,
                               Fade(PALETTE[cur.shape], 0.45f));
    }

    /* active piece / missile */
    for (int i = 0; i < cur.n; i++) {
        Rectangle r = CellRect(&cur, i);
        if (cur.missile) {
            DrawRectangle((int)r.x - 3, (int)r.y - 3, CELL + 6, CELL + 6, Fade(PALETTE[cur.shape], 0.25f));
            DrawBlock(r.x, r.y, CELL, PALETTE[cur.shape], 1.0f);
            DrawRectangleLines((int)r.x, (int)r.y, CELL, CELL, WHITE);
        } else {
            DrawBlock(r.x, r.y, CELL, PALETTE[cur.shape], 1.0f);
        }
    }

    /* bullets */
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (!bullets[i].on) continue;
        DrawRectangle((int)bullets[i].x - 5, (int)bullets[i].y - 10, 10, 20, Color{255, 240, 120, 70});
        DrawRectangle((int)bullets[i].x - 2, (int)bullets[i].y - 8, 4, 16, Color{255, 250, 190, 255});
    }

    DrawShip();

    /* frame */
    DrawRectangleLines(FIELD_X - 1, FIELD_Y - 1, FIELD_W + 2, FIELD_H + LANE_H + 2, RAYWHITE);
    DrawLine(FIELD_X, LANE_Y, FIELD_X + FIELD_W, LANE_Y, Color{255, 90, 90, 200});
}

static void DrawPanels(void)
{
    const Color purple = {200, 122, 255, 255}, blue = {120, 200, 255, 255};
    bool twoP = TwoPlayer();

    /* ---------- left: tetris player ---------- */
    int lx = 160;
    DrawTextCentered("TETRIS PLAYER", lx, 20, 26, purple);
    if (tetrisCpu) DrawTextCentered(TextFormat("CPU  (%s)", DIFF_NAMES[difficulty]), lx, 50, 16, ORANGE);
    else           DrawTextCentered(twoP ? "PLAYER 1" : "YOU", lx, 50, 16, GREEN);

    DrawText("NEXT", 40, 74, 18, GRAY);
    DrawRectangleLines(40, 96, 240, 100, Color{255, 255, 255, 60});
    DrawMiniPiece(nextShape, 160, 146, 20);

    DrawText("MISSILE CHARGES", 40, 220, 18, GRAY);
    for (int i = 0; i < MAX_CHARGES; i++) {
        Rectangle r = {40.0f + i * 62, 246, 54, 30};
        if (i < charges) { DrawRectangleRec(r, ORANGE); DrawRectangleLinesEx(r, 2, YELLOW); }
        else DrawRectangleLinesEx(r, 2, Color{255, 255, 255, 50});
    }
    DrawRectangle(40, 281, 178, 4, Color{255, 255, 255, 30});
    DrawRectangle(40, 281, (int)(178 * (charges < MAX_CHARGES ? chargeTimer / CHARGE_INTERVAL : 1.0f)), 4, ORANGE);
    DrawText("Clear lines or wait for charges", 40, 292, 14, GRAY);

    DrawText(TextFormat("LINES  %d", linesCleared), 40, 330, 22, RAYWHITE);
    DrawText(TextFormat("SCORE  %d", tetrisScore), 40, 360, 22, RAYWHITE);

    if (tetrisCpu) {
        DrawText("CPU CONTROLLED", 40, 440, 18, ORANGE);
        DrawText("It plans every drop and", 40, 468, 16, LIGHTGRAY);
        DrawText("aims missiles at your ship.", 40, 488, 16, LIGHTGRAY);
    } else {
        DrawText("CONTROLS", 40, 440, 18, purple);
        if (twoP) {
            DrawText("A / D   move", 40, 468, 18, LIGHTGRAY);
            DrawText("W       rotate", 40, 492, 18, LIGHTGRAY);
            DrawText("S       soft drop", 40, 516, 18, LIGHTGRAY);
            DrawText("E       hard drop", 40, 540, 18, LIGHTGRAY);
            DrawText("Q       launch missile", 40, 564, 18, LIGHTGRAY);
        } else {
            DrawText("A/D or LEFT/RIGHT  move", 40, 468, 17, LIGHTGRAY);
            DrawText("W or UP    rotate", 40, 492, 17, LIGHTGRAY);
            DrawText("S or DOWN  soft drop", 40, 516, 17, LIGHTGRAY);
            DrawText("E or SPACE hard drop", 40, 540, 17, LIGHTGRAY);
            DrawText("Q or X     missile", 40, 564, 17, LIGHTGRAY);
        }
    }
    DrawText("GOAL: crush the ship", 40, 640, 16, purple);
    DrawText("with block missiles!", 40, 660, 16, purple);

    /* ---------- right: ship pilot ---------- */
    int rx = SCREEN_W - 160;
    int px = SCREEN_W - 280;
    DrawTextCentered("SHIP PILOT", rx, 20, 26, blue);
    if (shipCpu) DrawTextCentered(TextFormat("CPU  (%s)", DIFF_NAMES[difficulty]), rx, 50, 16, ORANGE);
    else         DrawTextCentered(twoP ? "PLAYER 2" : "YOU", rx, 50, 16, GREEN);

    DrawText("HULL", px, 74, 18, GRAY);
    for (int i = 0; i < SHIP_MAX_HP; i++) {
        float x = px + 20.0f + i * 46, y = 118;
        Color c = i < shipHp ? blue : Color{255, 255, 255, 35};
        DrawTriangle(Vector2{x, y - 14}, Vector2{x - 15, y + 10}, Vector2{x + 15, y + 10}, c);
    }

    DrawText("DEMOLITION", px, 170, 18, GRAY);
    Rectangle bar = {(float)px, 196, 240, 22};
    DrawRectangleRec(bar, Color{255, 255, 255, 25});
    float frac = (float)destroyed / DEMOLISH_GOAL;
    if (frac > 1) frac = 1;
    DrawRectangle(px, 196, (int)(240 * frac), 22, Color{255, 200, 60, 255});
    DrawRectangleLinesEx(bar, 2, Color{255, 255, 255, 80});
    DrawText(TextFormat("%d / %d blocks", destroyed, DEMOLISH_GOAL), px, 224, 16, LIGHTGRAY);

    int secs = (int)elapsed;
    DrawText(TextFormat("TIME  %02d:%02d", secs / 60, secs % 60), px, 290, 22, RAYWHITE);

    if (shipCpu) {
        DrawText("CPU CONTROLLED", px, 440, 18, ORANGE);
        DrawText("It dodges missiles and", px, 468, 16, LIGHTGRAY);
        DrawText("targets your nearly-full rows.", px, 488, 16, LIGHTGRAY);
    } else {
        DrawText("CONTROLS", px, 440, 18, blue);
        if (twoP) {
            DrawText("LEFT / RIGHT   move", px, 468, 18, LIGHTGRAY);
            DrawText("UP / R-SHIFT   fire", px, 492, 18, LIGHTGRAY);
        } else {
            DrawText("LEFT/RIGHT or A/D  move", px, 468, 17, LIGHTGRAY);
            DrawText("UP / SPACE / W     fire", px, 492, 17, LIGHTGRAY);
        }
    }
    DrawText("P pause   ESC quit", px, 540, 18, LIGHTGRAY);

    DrawText("GOAL: shoot the stack", px, 640, 16, blue);
    DrawText("apart & dodge missiles!", px, 660, 16, blue);
}

static void DrawBackground(void)
{
    ClearBackground(Color{5, 6, 16, 255});
    for (int i = 0; i < MAX_STARS; i++) {
        unsigned char a = (unsigned char)(60 + stars[i].speed * 2);
        DrawRectangle((int)stars[i].x, (int)stars[i].y, stars[i].speed > 50 ? 2 : 1, stars[i].speed > 50 ? 2 : 1, Color{255, 255, 255, a});
    }
}

static void DrawParticles(void)
{
    for (int i = 0; i < MAX_PARTICLES; i++) {
        Particle *p = &particles[i];
        if (p->life <= 0) continue;
        float a = p->life / p->max;
        DrawRectangle((int)p->p.x, (int)p->p.y, (int)p->size, (int)p->size, Fade(p->c, a));
    }
}

static void DrawTitle(void)
{
    DrawRectangle(0, 0, SCREEN_W, SCREEN_H, Color{0, 0, 0, 150});
    DrawTextCentered("GALAGATRIS", SCREEN_W / 2, 50, 80, RAYWHITE);
    DrawTextCentered("Galaga  x  Tetris", SCREEN_W / 2, 138, 24, LIGHTGRAY);
    DrawTextCentered("CHOOSE YOUR SIDE", SCREEN_W / 2, 200, 22, YELLOW);

    static const char *titles[3] = {"1   PLAY AS TETRIS", "2   PLAY AS SHIP", "3   TWO PLAYERS"};
    static const char *subs[3] = {"You drop the blocks - the CPU flies the ship",
                                  "You fly the ship - the CPU drops the blocks",
                                  "Local versus on one keyboard"};
    for (int i = 0; i < 3; i++) {
        Rectangle r = {SCREEN_W / 2.0f - 250, 238.0f + i * 80, 500, 68};
        bool sel = (i == menuSel);
        DrawRectangleRec(r, sel ? Color{255, 255, 255, 40} : Color{255, 255, 255, 12});
        DrawRectangleLinesEx(r, sel ? 3.0f : 1.0f, sel ? YELLOW : Color{255, 255, 255, 70});
        DrawTextCentered(titles[i], SCREEN_W / 2, (int)r.y + 9, 28, sel ? YELLOW : RAYWHITE);
        DrawTextCentered(subs[i], SCREEN_W / 2, (int)r.y + 43, 16, LIGHTGRAY);
    }

    bool cpuInvolved = menuSel != 2;
    DrawTextCentered(TextFormat("CPU DIFFICULTY:   <  %s  >", DIFF_NAMES[difficulty]),
                     SCREEN_W / 2, 490, 24, cpuInvolved ? RAYWHITE : Color{255, 255, 255, 60});

    if (menuSel == 0) {
        DrawTextCentered("A/D or arrows move   W/UP rotate   S/DOWN soft   E/SPACE hard   Q/X missile",
                         SCREEN_W / 2, 540, 16, GRAY);
    } else if (menuSel == 1) {
        DrawTextCentered("LEFT/RIGHT or A/D move   hold UP, SPACE or W to fire",
                         SCREEN_W / 2, 540, 16, GRAY);
    } else {
        DrawTextCentered("P1 TETRIS:  A/D move   W rotate   S soft   E hard   Q missile",
                         SCREEN_W / 2, 535, 16, GRAY);
        DrawTextCentered("P2 SHIP:  LEFT/RIGHT move   UP or R-SHIFT fire",
                         SCREEN_W / 2, 558, 16, GRAY);
    }

    DrawTextCentered(TextFormat("Ship wins: demolish %d blocks, or the stack hits the ceiling.", DEMOLISH_GOAL),
                     SCREEN_W / 2, 604, 18, LIGHTGRAY);
    DrawTextCentered("Tetris wins: the ship's hull hits zero. Clear lines to earn missiles!",
                     SCREEN_W / 2, 630, 18, LIGHTGRAY);

    if ((int)(GetTime() * 2) % 2 == 0)
        DrawTextCentered("UP/DOWN select    LEFT/RIGHT difficulty    ENTER start",
                         SCREEN_W / 2, 678, 20, YELLOW);
}

static void DrawOver(void)
{
    DrawRectangle(0, 0, SCREEN_W, SCREEN_H, Color{0, 0, 0, 170});
    Color c = winner == WIN_SHIP ? Color{120, 200, 255, 255} : Color{200, 122, 255, 255};
    DrawTextCentered(winner == WIN_SHIP ? "SHIP PILOT WINS!" : "TETRIS PLAYER WINS!", SCREEN_W / 2, 230, 64, c);
    DrawTextCentered(winReason, SCREEN_W / 2, 310, 24, LIGHTGRAY);
    int secs = (int)elapsed;
    DrawTextCentered(TextFormat("Time %02d:%02d   Lines %d   Blocks destroyed %d",
                                secs / 60, secs % 60, linesCleared, destroyed),
                     SCREEN_W / 2, 360, 22, RAYWHITE);
    DrawTextCentered("ENTER = rematch     M = menu     ESC = quit", SCREEN_W / 2, 450, 26, YELLOW);
}

/* ------------------------------ main ------------------------------------ */
int main(void)
{
    InitWindow(SCREEN_W, SCREEN_H, "Galagatris - Galaga x Tetris");
    SetTargetFPS(60);

    for (int i = 0; i < MAX_STARS; i++)
        stars[i] = Star{(float)GetRandomValue(0, SCREEN_W), (float)GetRandomValue(0, SCREEN_H),
                          (float)GetRandomValue(15, 90)};
    ResetGame();
    screen = SCREEN_TITLE;

    while (!WindowShouldClose()) {
        float dt = GetFrameTime();
        if (dt > 0.05f) dt = 0.05f;

        switch (screen) {
            case SCREEN_TITLE:
                UpdateEffects(dt);
                if (IsKeyPressed(KEY_UP)   || IsKeyPressed(KEY_W)) menuSel = (menuSel + 2) % 3;
                if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) menuSel = (menuSel + 1) % 3;
                if (IsKeyPressed(KEY_LEFT)  || IsKeyPressed(KEY_A)) difficulty = (difficulty + 2) % 3;
                if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) difficulty = (difficulty + 1) % 3;
                if (IsKeyPressed(KEY_ONE))   { menuSel = 0; StartGame(); }
                else if (IsKeyPressed(KEY_TWO))   { menuSel = 1; StartGame(); }
                else if (IsKeyPressed(KEY_THREE)) { menuSel = 2; StartGame(); }
                else if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)) StartGame();
                break;
            case SCREEN_PLAY:
                UpdateEffects(dt);
                if (IsKeyPressed(KEY_P)) screen = SCREEN_PAUSE;
                else UpdatePlay(dt);
                break;
            case SCREEN_PAUSE:
                if (IsKeyPressed(KEY_P)) screen = SCREEN_PLAY;
                if (IsKeyPressed(KEY_M)) { ResetGame(); screen = SCREEN_TITLE; }
                break;
            case SCREEN_OVER:
                UpdateEffects(dt);
                if (IsKeyPressed(KEY_ENTER)) StartGame();
                if (IsKeyPressed(KEY_M)) { ResetGame(); screen = SCREEN_TITLE; }
                break;
        }

        BeginDrawing();
        DrawBackground();

        Camera2D cam = {};
        cam.zoom = 1.0f;
        if (shake > 0) {
            cam.offset = Vector2{(float)GetRandomValue(-4, 4) * shake * 2,
                                   (float)GetRandomValue(-4, 4) * shake * 2};
        }
        BeginMode2D(cam);
        DrawField();
        DrawParticles();
        EndMode2D();

        DrawPanels();

        if (screen == SCREEN_TITLE) DrawTitle();
        if (screen == SCREEN_OVER)  DrawOver();
        if (screen == SCREEN_PAUSE) {
            DrawRectangle(0, 0, SCREEN_W, SCREEN_H, Color{0, 0, 0, 150});
            DrawTextCentered("PAUSED", SCREEN_W / 2, 300, 64, RAYWHITE);
            DrawTextCentered("P = resume      M = main menu", SCREEN_W / 2, 380, 24, LIGHTGRAY);
        }
        EndDrawing();
    }

    CloseWindow();
    return 0;
}
