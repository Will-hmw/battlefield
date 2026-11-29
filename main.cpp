#include "raylib.h"
#include <vector>

int main() {
    InitWindow(1280, 720, "Battlefield");
    SetTargetFPS(60);
    DisableCursor();

    Camera3D camera = {};
    camera.position = {0.0f, 1.7f, 4.0f};
    camera.target   = {0.0f, 1.7f, 0.0f};
    camera.up       = {0.0f, 1.0f, 0.0f};
    camera.fovy     = 70.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    struct Box { Vector3 pos; Vector3 size; };
    std::vector<Box> walls = {
        {{ 0, 1.5f, -10}, {20, 3, 1}},
        {{ 0, 1.5f,  10}, {20, 3, 1}},
        {{-10, 1.5f, 0},  {1, 3, 20}},
        {{ 10, 1.5f, 0},  {1, 3, 20}},
        {{ 3, 1.0f, -3},  {2, 2, 2}},
    };

    while (!WindowShouldClose()) {
        UpdateCamera(&camera, CAMERA_FIRST_PERSON);

        BeginDrawing();
        ClearBackground(SKYBLUE);
        BeginMode3D(camera);
            DrawPlane({0, 0, 0}, {20, 20}, DARKGREEN);
            for (auto& w : walls) {
                DrawCubeV(w.pos, w.size, GRAY);
                DrawCubeWiresV(w.pos, w.size, BLACK);
            }
        EndMode3D();
        DrawLine(640, 350, 640, 370, RED);
        DrawLine(630, 360, 650, 360, RED);
        DrawFPS(10, 10);
        EndDrawing();
    }
    CloseWindow();
    return 0;
}
