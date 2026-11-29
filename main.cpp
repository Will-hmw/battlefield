#include "raylib.h"
#include "raymath.h"
#include <vector>
#include <cmath>

struct Wall   { Vector3 pos; Vector3 size; };
struct Target { Vector3 pos; float hp; };
enum Stance { STAND, CROUCH, PRONE };

// ---------- Reglages du personnage ----------
static const Vector3 TARGET_SIZE = {1.0f, 2.0f, 1.0f};
static const int   MAX_AMMO     = 30;
static const float RADIUS       = 0.3f;   // demi-largeur du joueur
static const float GRAVITY      = 15.0f;
static const float JUMP_SPEED   = 5.5f;
static const float SPEED_WALK   = 4.0f;
static const float SPEED_SPRINT = 7.0f;
static const float SPEED_CROUCH = 2.0f;
static const float SPEED_PRONE  = 1.0f;
static const float SLIDE_SPEED  = 9.0f;   // vitesse au debut de la glissade
static const float SLIDE_END    = 2.0f;   // vitesse a la fin
static const float SLIDE_TIME   = 0.9f;   // duree de la glissade
static const float MOUSE_SENS   = 0.0025f;

static float HeightOf(Stance s) { return s == STAND ? 1.8f : (s == CROUCH ? 1.1f : 0.6f); }
static float EyeOf(Stance s)    { return s == STAND ? 1.7f : (s == CROUCH ? 1.0f : 0.4f); }

static BoundingBox BoxOf(Vector3 c, Vector3 s) {
    return BoundingBox{{c.x - s.x / 2, c.y - s.y / 2, c.z - s.z / 2},
                       {c.x + s.x / 2, c.y + s.y / 2, c.z + s.z / 2}};
}

// Le joueur est une boite : feet = position des pieds, h = hauteur
static bool Overlap(Vector3 feet, float h, const BoundingBox& b) {
    return feet.x + RADIUS > b.min.x && feet.x - RADIUS < b.max.x &&
           feet.z + RADIUS > b.min.z && feet.z - RADIUS < b.max.z &&
           feet.y + h      > b.min.y && feet.y + 0.01f  < b.max.y;
}

static float Approach(float v, float target, float step) {
    return v < target ? fminf(v + step, target) : fmaxf(v - step, target);
}

struct Player {
    Vector3 pos{0, 0, 6};      // pieds
    Vector3 vel{0, 0, 0};
    Vector3 slideDir{0, 0, -1};
    float yaw = 0, pitch = 0;
    float eye = 1.7f;          // hauteur des yeux (lissee)
    float slideTime = 0;
    Stance stance = STAND;
    bool onGround = true;
    bool sliding = false;
};

int main() {
    InitWindow(1280, 720, "Battlefield");
    SetTargetFPS(60);
    DisableCursor();

    Camera3D camera = {};
    camera.up = {0.0f, 1.0f, 0.0f};
    camera.fovy = 70.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    std::vector<Wall> walls = {
        {{ 0, 1.5f, -10}, {20, 3, 1}},
        {{ 0, 1.5f,  10}, {20, 3, 1}},
        {{-10, 1.5f, 0},  {1, 3, 20}},
        {{ 10, 1.5f, 0},  {1, 3, 20}},
        {{ 3, 1.0f, -3},  {2, 2, 2}},
        {{-4, 0.4f, -2},  {3, 0.8f, 1}},   // muret bas : on peut sauter dessus
    };
    std::vector<Target> targets = {
        {{-5, 1.0f, -7}, 100}, {{0, 1.0f, -8}, 100}, {{6, 1.0f, -6}, 100},
        {{-7, 1.0f, 2},  100}, {{7, 1.0f, 4},  100},
    };

    Player p;
    int ammo = MAX_AMMO, score = 0, frame = 0;
    float hitTimer = 0.0f;

    while (!WindowShouldClose()) {
        float dt = fminf(GetFrameTime(), 0.05f);
        frame++;

        // Obstacles de cette frame
        std::vector<BoundingBox> solids;
        for (auto& w : walls)   solids.push_back(BoxOf(w.pos, w.size));
        for (auto& t : targets) solids.push_back(BoxOf(t.pos, TARGET_SIZE));
        auto hits = [&](Vector3 feet, float h) {
            for (auto& b : solids) if (Overlap(feet, h, b)) return true;
            return false;
        };

        // ---------- Regard (souris + fleches) ----------
        if (IsKeyPressed(KEY_TAB)) { if (IsCursorHidden()) EnableCursor(); else DisableCursor(); }
        if (IsCursorHidden() && frame > 5) {            // on ignore les premieres frames
            Vector2 md = GetMouseDelta();
            md.x = Clamp(md.x, -80.0f, 80.0f);          // et les sauts brusques
            md.y = Clamp(md.y, -80.0f, 80.0f);
            p.yaw   -= md.x * MOUSE_SENS;
            p.pitch -= md.y * MOUSE_SENS;
        }
        if (IsKeyDown(KEY_LEFT))  p.yaw   += 1.8f * dt;
        if (IsKeyDown(KEY_RIGHT)) p.yaw   -= 1.8f * dt;
        if (IsKeyDown(KEY_UP))    p.pitch += 1.8f * dt;
        if (IsKeyDown(KEY_DOWN))  p.pitch -= 1.8f * dt;
        p.pitch = Clamp(p.pitch, -1.5f, 1.5f);

        // ---------- Directions de deplacement ----------
        Vector3 fwdFlat   = {-sinf(p.yaw), 0, -cosf(p.yaw)};
        Vector3 rightFlat = { cosf(p.yaw), 0, -sinf(p.yaw)};
        float f = (IsKeyDown(KEY_W) ? 1.0f : 0.0f) - (IsKeyDown(KEY_S) ? 1.0f : 0.0f);
        float s = (IsKeyDown(KEY_D) ? 1.0f : 0.0f) - (IsKeyDown(KEY_A) ? 1.0f : 0.0f);
        Vector3 wish = {fwdFlat.x * f + rightFlat.x * s, 0, fwdFlat.z * f + rightFlat.z * s};
        bool wishing = Vector3Length(wish) > 0.001f;
        if (wishing) wish = Vector3Normalize(wish);

        float hspeed = sqrtf(p.vel.x * p.vel.x + p.vel.z * p.vel.z);
        bool sprinting = IsKeyDown(KEY_LEFT_SHIFT) && p.stance == STAND && f > 0 &&
                         p.onGround && !p.sliding;

        auto canBe = [&](Stance st) { return !hits(p.pos, HeightOf(st)); };

        // ---------- Postures ----------
        if (IsKeyPressed(KEY_C)) {
            if (p.stance == STAND) {
                if (sprinting && hspeed > 5.5f) {                  // course + C = glissade
                    p.sliding = true;
                    p.slideTime = SLIDE_TIME;
                    p.slideDir = {p.vel.x / hspeed, 0, p.vel.z / hspeed};
                    p.stance = CROUCH;
                } else {
                    p.stance = CROUCH;
                }
            } else if (p.stance == CROUCH) {
                p.sliding = false;
                if (canBe(STAND)) p.stance = STAND;
            } else if (canBe(CROUCH)) {
                p.stance = CROUCH;
            }
        }
        if (IsKeyPressed(KEY_X)) {
            p.sliding = false;
            if (p.stance != PRONE) p.stance = PRONE;
            else if (canBe(STAND)) p.stance = STAND;
            else if (canBe(CROUCH)) p.stance = CROUCH;
        }
        if (IsKeyPressed(KEY_SPACE)) {
            if (p.sliding) {                                        // saut depuis la glissade
                p.sliding = false;
                if (canBe(STAND)) { p.stance = STAND; p.vel.y = JUMP_SPEED; p.onGround = false; }
            } else if (p.stance != STAND) {                         // se relever
                if (canBe(STAND)) p.stance = STAND;
            } else if (p.onGround) {                                // sauter
                p.vel.y = JUMP_SPEED;
                p.onGround = false;
            }
        }

        // ---------- Vitesse horizontale ----------
        if (p.sliding) {
            p.slideTime -= dt;
            float sp = Lerp(SLIDE_END, SLIDE_SPEED, fmaxf(p.slideTime, 0.0f) / SLIDE_TIME);
            p.vel.x = p.slideDir.x * sp;
            p.vel.z = p.slideDir.z * sp;
            if (p.slideTime <= 0) p.sliding = false;
        } else if (p.onGround) {
            float sp = p.stance == PRONE ? SPEED_PRONE
                     : p.stance == CROUCH ? SPEED_CROUCH
                     : (sprinting ? SPEED_SPRINT : SPEED_WALK);
            float step = 50.0f * dt;
            p.vel.x = Approach(p.vel.x, wish.x * sp, step);
            p.vel.z = Approach(p.vel.z, wish.z * sp, step);
        } else if (wishing) {                                       // controle en l'air
            float cap = fmaxf(hspeed, SPEED_WALK);
            p.vel.x += wish.x * 12.0f * dt;
            p.vel.z += wish.z * 12.0f * dt;
            float ns = sqrtf(p.vel.x * p.vel.x + p.vel.z * p.vel.z);
            if (ns > cap) { p.vel.x *= cap / ns; p.vel.z *= cap / ns; }
        }

        // ---------- Gravite et collisions ----------
        p.vel.y -= GRAVITY * dt;
        float h = HeightOf(p.stance);

        Vector3 t = p.pos;
        t.x += p.vel.x * dt;
        if (!hits(t, h)) p.pos.x = t.x; else p.vel.x = 0;
        t = p.pos;
        t.z += p.vel.z * dt;
        if (!hits(t, h)) p.pos.z = t.z; else p.vel.z = 0;

        p.pos.y += p.vel.y * dt;
        p.onGround = false;
        if (p.pos.y <= 0) { p.pos.y = 0; if (p.vel.y < 0) p.vel.y = 0; p.onGround = true; }
        for (auto& b : solids) {
            if (Overlap(p.pos, h, b)) {
                if (p.vel.y <= 0) { p.pos.y = b.max.y; p.vel.y = 0; p.onGround = true; }  // atterrit dessus
                else              { p.pos.y = b.min.y - h - 0.001f; p.vel.y = 0; }        // tape le plafond
            }
        }

        // ---------- Camera ----------
        float targetEye = p.sliding ? 0.8f : EyeOf(p.stance);
        p.eye = Lerp(p.eye, targetEye, 1.0f - expf(-12.0f * dt));
        bool fast = sprinting || p.sliding;
        camera.fovy = Lerp(camera.fovy, fast ? 78.0f : 70.0f, 1.0f - expf(-8.0f * dt));

        Vector3 eyePos = {p.pos.x, p.pos.y + p.eye, p.pos.z};
        Vector3 fwd = {-sinf(p.yaw) * cosf(p.pitch), sinf(p.pitch), -cosf(p.yaw) * cosf(p.pitch)};
        camera.position = eyePos;
        camera.target   = Vector3Add(eyePos, fwd);

        // ---------- Rechargement et tir ----------
        if (IsKeyPressed(KEY_R)) ammo = MAX_AMMO;
        if (IsCursorHidden() && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && ammo > 0) {
            ammo--;
            Ray ray = {eyePos, fwd};
            float wallDist = 1e9f;
            for (auto& w : walls) {
                RayCollision c = GetRayCollisionBox(ray, BoxOf(w.pos, w.size));
                if (c.hit && c.distance < wallDist) wallDist = c.distance;
            }
            int hitIdx = -1;
            float best = wallDist;
            for (size_t i = 0; i < targets.size(); i++) {
                RayCollision c = GetRayCollisionBox(ray, BoxOf(targets[i].pos, TARGET_SIZE));
                if (c.hit && c.distance < best) { best = c.distance; hitIdx = (int)i; }
            }
            if (hitIdx >= 0) {
                targets[hitIdx].hp -= 35.0f;
                hitTimer = 0.15f;
                if (targets[hitIdx].hp <= 0) { targets.erase(targets.begin() + hitIdx); score += 100; }
            }
        }
        if (hitTimer > 0) hitTimer -= dt;

        // ---------- Affichage ----------
        BeginDrawing();
        ClearBackground(SKYBLUE);
        BeginMode3D(camera);
            DrawPlane({0, 0, 0}, {20, 20}, DARKGREEN);
            for (auto& w : walls) {
                DrawCubeV(w.pos, w.size, GRAY);
                DrawCubeWiresV(w.pos, w.size, BLACK);
            }
            for (auto& tg : targets) {
                Color col = (tg.hp > 65) ? RED : (tg.hp > 30 ? ORANGE : YELLOW);
                DrawCubeV(tg.pos, TARGET_SIZE, col);
                DrawCubeWiresV(tg.pos, TARGET_SIZE, BLACK);
            }
        EndMode3D();

        DrawLine(640, 350, 640, 370, RED);
        DrawLine(630, 360, 650, 360, RED);
        if (hitTimer > 0) {
            DrawLine(625, 345, 635, 355, WHITE); DrawLine(655, 345, 645, 355, WHITE);
            DrawLine(625, 375, 635, 365, WHITE); DrawLine(655, 375, 645, 365, WHITE);
        }

        float spd = sqrtf(p.vel.x * p.vel.x + p.vel.z * p.vel.z);
        bool moving = spd > 0.3f;
        const char* label =
            p.sliding ? "GLISSADE" :
            !p.onGround ? "EN L'AIR" :
            p.stance == PRONE ? (moving ? "COUCHE (RAMPE)" : "COUCHE") :
            p.stance == CROUCH ? (moving ? "ACCROUPI (MARCHE)" : "ACCROUPI") :
            sprinting ? "COURSE" : (moving ? "MARCHE" : "DEBOUT");

        DrawFPS(10, 10);
        DrawText("ZQSD bouger | Shift courir | Espace sauter | C accroupi | X couche", 10, 36, 16, WHITE);
        DrawText("Shift + avant puis C = glissade | Fleches = regarder | Tab = souris", 10, 56, 16, WHITE);
        DrawText(TextFormat("%s  %.1f m/s", label, spd), 20, 640, 24, YELLOW);
        DrawText(TextFormat("Munitions : %d / %d", ammo, MAX_AMMO), 20, 670, 28, WHITE);
        DrawText(TextFormat("Score : %d", score), 1100, 670, 28, WHITE);
        if (ammo == 0) DrawText("Appuie sur R pour recharger", 470, 400, 28, YELLOW);
        EndDrawing();
    }
    CloseWindow();
    return 0;
}
