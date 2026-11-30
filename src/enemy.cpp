// TODO: prevent overlapping spawns
// smoothen random zig-zag motion of special enemies

#include "enemy.hpp"

#include <algorithm>
#include <cmath>

#include "player.hpp"
#include "projectile.hpp"

RegularEnemy regularEnemies[MAX_REGULAR_ENEMIES];
SpecialEnemy specialEnemies[MAX_SPECIAL_ENEMIES];
EnergyPickup energyPickups[MAX_ENERGY_PICKUPS];
Texture2D regularEnemyTexture;
Texture2D specialEnemyTexture;
Texture2D bossEnemyTexture;
BossEnemy bossEnemy;

float regularEnemySpawnTimer = 0.0f;
float regularEnemySpawnInterval = 1.0f;
float regularEnemySpeed = 100.0f;
float specialEnemySpawnTimer = 0.0f;
float specialEnemySpawnInterval = 2.5f;
float specialEnemySpeed = 120.0f;
int regularEnemyHP = REGULAR_ENEMY_HP;
int specialEnemyHP = SPECIAL_ENEMY_HP;
int regularEnemiesToSpawn = 0;
int specialEnemiesToSpawn = 0;
int regularEnemiesToDefeat = 0;
int specialEnemiesToDefeat = 0;

void startWave(int waveNumber) {
    resetBossProjectiles();
    bossEnemy.active = waveNumber % BOSS_FIGHT_WAVE == 0;
    bossEnemy.HP = BOSS_ENEMY_HP;
    bossEnemy.lastDamageTakenTime = -1.0f;
    bossEnemy.pos = {(float)SCREEN_WIDTH / 2.0f, 170.0f};
    bossEnemy.projectileTimer = 0.0f;

    const int countSteps = std::min((waveNumber - 1) / 2, 6);
    const int specialCountSteps = std::min((waveNumber - 1) / 4, 3);
    const int speedSteps = std::min((waveNumber - 1) / 2, 8);
    const int hitPointSteps = std::min((waveNumber - 1) / 4, 4);
    const int spawnRateSteps = std::min((waveNumber - 1) / 2, 10);

    regularEnemiesToSpawn = bossEnemy.active ? 0 : 12 + countSteps * 2;
    specialEnemiesToSpawn = bossEnemy.active ? 0 : 3 + specialCountSteps;
    regularEnemiesToDefeat = regularEnemiesToSpawn;
    specialEnemiesToDefeat = specialEnemiesToSpawn;
    regularEnemySpeed = 100.0f * (1.0f + speedSteps * 0.05f);
    specialEnemySpeed = 120.0f * (1.0f + speedSteps * 0.05f);
    regularEnemySpawnInterval = std::max(0.5f, 1.0f - spawnRateSteps * 0.05f);
    specialEnemySpawnInterval = std::max(1.5f, 2.5f - spawnRateSteps * 0.1f);
    regularEnemyHP = REGULAR_ENEMY_HP + hitPointSteps * 25;
    specialEnemyHP = SPECIAL_ENEMY_HP + hitPointSteps * 50;
    regularEnemySpawnTimer = 0.0f;
    specialEnemySpawnTimer = 0.0f;
}

bool isWaveComplete() {
    if (regularEnemiesToSpawn > 0 || specialEnemiesToSpawn > 0 || regularEnemiesToDefeat > 0 ||
        specialEnemiesToDefeat > 0) {
        return false;
    }

    for (const RegularEnemy& enemy : regularEnemies) {
        if (enemy.active) return false;
    }

    for (const SpecialEnemy& enemy : specialEnemies) {
        if (enemy.active) return false;
    }

    if (bossEnemy.active) return false;

    return true;
}

void registerRegularEnemyDefeat() { regularEnemiesToDefeat--; }

void registerSpecialEnemyDefeat() { specialEnemiesToDefeat--; }

void queueRegularEnemyReplacement() { regularEnemiesToSpawn++; }

void queueSpecialEnemyReplacement() { specialEnemiesToSpawn++; }

void resetEnemies() {
    bossEnemy.active = false;

    for (RegularEnemy& enemy : regularEnemies) enemy.active = false;

    for (SpecialEnemy& enemy : specialEnemies) {
        enemy.active = false;
        enemy.randomZigZagMotionTimer = 0.0f;
        enemy.randomness = 0;
    }

    for (EnergyPickup& pickup : energyPickups) pickup.active = false;

    regularEnemySpawnTimer = 0.0f;
    specialEnemySpawnTimer = 0.0f;
    regularEnemiesToSpawn = 0;
    specialEnemiesToSpawn = 0;
    regularEnemiesToDefeat = 0;
    specialEnemiesToDefeat = 0;
}

void updateBossEnemy() {
    if (!bossEnemy.active) return;

    bossEnemy.projectileTimer += GetFrameTime();

    if (bossEnemy.projectileTimer < 1.5f) return;

    bossEnemy.projectileTimer = 0.0f;
    const float visibleLeft = 63.0f;
    const float visibleRight = 437.0f;
    const float visibleBottom = 390.0f;

    // convert the visible bottom-centre from texture coordinates to screen coordinates
    const Vector2 bossMuzzlePos = {
        bossEnemy.pos.x - bossEnemy.dimensions.x / 2.0f +
            (visibleLeft + visibleRight) / 2.0f / bossEnemyTexture.width * bossEnemy.dimensions.x,
        bossEnemy.pos.y - bossEnemy.dimensions.y / 2.0f +
            visibleBottom / bossEnemyTexture.height * bossEnemy.dimensions.y};

    // aim the projectiles at the player's current position
    // direction vector, d = (dx, dy) -> tells how far the projectile needs to travel
    // to horizontally and vertically reach the player
    Vector2 playerCenter = {player.pos.x + player.dimensions.x / 2.0f,
                            player.pos.y + player.dimensions.y / 2.0f};
    const float dx = playerCenter.x - bossMuzzlePos.x;
    const float dy = playerCenter.y - bossMuzzlePos.y;

    // (direction vector -> angle) so the aiming direction can be easily adjusted
    // (by adding or subtracting spread)
    // while keeping the projectile's speed independent of its direction
    // since representing direction as an angle makes it easier to rotate
    // the direction without changing its magnitude (speed)
    // whereas modifying the X and Y components directly can
    // unintentionally change the vector's magnitude

    // (dx, dy) -> angle theta
    // tan (theta) = dy/dx
    // theta = tan inverse (dy/dx)

    // NOTE: std::atan2 (tan inverse) considers the sign of both coords
    //       (unlike std::atan)
    //       which allows it to correctly identify the direction
    //       in all four quadrants
    //       and also handles dx == 0 cases
    const float theta = std::atan2(dy, dx);  // original aiming angle

    const float bossShootingSpeed = 350.0f;

    // controls the angular gap between shots
    const float spread = 0.18f;  // radians

    // known:
    // - the angle at which the boss should shoot
    // - shooting speed of the boss
    // to calculate: velocity of the boss' projectile
    // for a vector with magnitude r and angle theta
    // x = r*cos(theta) and y = r*sin(theta)
    for (int i = 0; i < BOSS_PROJECTILES_COUNT; i++) {
        // deviation: how far each projectile deviates from the original aiming angle (theta)
        // for n projectiles, deviation = i - ((n-1)/2)
        // i = 0, 1, 2, 3
        // deviation = -1.5, -0.5, +0.5, +1.5
        // each deviation value -> symmetrical around 0
        float deviation = i - (((float)BOSS_PROJECTILES_COUNT - 1.0f) / 2.0f);
        const float projectileAngle = theta + (deviation * spread);
        Vector2 bossProjectileVelocity = {std::cos(projectileAngle) * bossShootingSpeed,
                                          std::sin(projectileAngle) * bossShootingSpeed};
        spawnBossProjectile(bossMuzzlePos, bossProjectileVelocity);
    }
}

void drawBossEnemy() {
    if (!bossEnemy.active) return;

    Rectangle srcRect = {0.0f, 0.0f, (float)bossEnemyTexture.width, (float)bossEnemyTexture.height};
    Rectangle destRect = {bossEnemy.pos.x, bossEnemy.pos.y, bossEnemy.dimensions.x,
                          bossEnemy.dimensions.y};
    Vector2 origin = {bossEnemy.dimensions.x / 2.0f, bossEnemy.dimensions.y / 2.0f};
    DrawTexturePro(bossEnemyTexture, srcRect, destRect, origin, 180.0f, WHITE);

    const float visibleTop = 110.0f;
    const float visibleTopPosition = bossEnemy.pos.y - bossEnemy.dimensions.y / 2.0f +
                                     visibleTop / bossEnemyTexture.height * bossEnemy.dimensions.y;
    DrawRectangle((int)(bossEnemy.pos.x - 100.0f), (int)(visibleTopPosition - 18.0f), 200, 8,
                  DARKGRAY);
    DrawRectangle((int)(bossEnemy.pos.x - 100.0f), (int)(visibleTopPosition - 18.0f),
                  (int)(200.0f * bossEnemy.HP / BOSS_ENEMY_HP), 8, RED);
}

void spawnRegularEnemies() {
    if (regularEnemiesToSpawn <= 0) return;

    regularEnemySpawnTimer += GetFrameTime();

    if (regularEnemySpawnTimer < regularEnemySpawnInterval) {
        return;
    } else {
        regularEnemySpawnTimer = 0.0f;
    }

    // TraceLog(LOG_INFO, "Spawn attempt. Timer: %.2f", regularEnemySpawnTimer);
    for (RegularEnemy& enemy : regularEnemies) {
        if (!enemy.active) {
            enemy.active = true;
            // TraceLog(LOG_INFO, "Enemy spawned!");
            // NOTE:
            // GetRandomValue() uses a pseudo random number generator,
            // and produces a sequence of numbers that appears random but is deterministic.
            // Without seeding, it might give the same sequence every time the game is launched.
            // SetRandomSeed() changes the starting state of that generator.

            // NOTE:
            // reusing an inactive enemy slot does NOT reset its previous state
            // its position, velocity, HP, etc. retain their old values
            // that is why it is important to explicitly initialise (reinitialise)
            // the necessary fields whenever spawning an enemy

            // lack of pos.y reinit caused non-continuous spawning
            // because when the enemy using this slot goes out of the screen
            // and that slot becomes inactive
            // its pos.y still remains the same
            // so it's important to reinit it
            // and same with HP

            // pos represents the center
            enemy.HP = regularEnemyHP;
            enemy.lastDamageTakenTime = -1.0f;
            enemy.pos.x = (float)GetRandomValue((int)(enemy.dimensions.x / 2),
                                                SCREEN_WIDTH - (int)(enemy.dimensions.x / 2.0f));
            enemy.pos.y = -enemy.dimensions.y / 2.0f;

            enemy.velocity = {0.0f, regularEnemySpeed};
            regularEnemiesToSpawn--;
            break;
        }
    }
}

void spawnSpecialEnemies() {
    if (specialEnemiesToSpawn <= 0) return;

    specialEnemySpawnTimer += GetFrameTime();

    if (specialEnemySpawnTimer < specialEnemySpawnInterval) {
        return;
    } else {
        specialEnemySpawnTimer = 0.0f;
    }

    for (SpecialEnemy& enemy : specialEnemies) {
        if (!enemy.active) {
            enemy.active = true;
            enemy.HP = specialEnemyHP;
            enemy.lastDamageTakenTime = -1.0f;
            enemy.pos.x = (float)GetRandomValue((int)(enemy.dimensions.x / 2),
                                                SCREEN_WIDTH - (int)(enemy.dimensions.x / 2.0f));
            enemy.pos.y = -enemy.dimensions.y / 2.0f;
            enemy.velocity = {0.0f, specialEnemySpeed};
            specialEnemiesToSpawn--;
            break;
        }
    }
}

void moveRegularEnemies() {
    // int activeCount = 0;
    const float dt = GetFrameTime();

    for (RegularEnemy& enemy : regularEnemies) {
        if (!enemy.active) continue;

        // activeCount++;

        enemy.pos.x += enemy.velocity.x * dt;
        enemy.pos.y += enemy.velocity.y * dt;

        // remove enemy when it's outta the screen
        // conditions:
        // if the right edge crosses the left boundary of the screen
        // or left edge crosses right boundary
        // or bottom edge crosses upper boundary
        // or top edge crosses lower boundary
        if (enemy.pos.x + enemy.dimensions.x / 2.0f < 0.0f ||
            enemy.pos.x - enemy.dimensions.x / 2.0f > (float)SCREEN_WIDTH ||
            enemy.pos.y + enemy.dimensions.y / 2.0f < 0.0f ||
            enemy.pos.y - enemy.dimensions.y / 2.0f > (float)SCREEN_HEIGHT) {
            enemy.active = false;
            queueRegularEnemyReplacement();
            // activeCount--;
        }
    }

    // TraceLog(LOG_INFO, "Active enemies: %d", activeCount);
}

// to facilitate random zig-zag motion
const float specialEnemyRandomZigZagMotionInterval = 1.5f;

void moveSpecialEnemies() {
    const float dt = GetFrameTime();

    for (SpecialEnemy& enemy : specialEnemies) {
        enemy.randomZigZagMotionTimer += dt;
        if (!enemy.active) continue;

        // basic and abrupt random zig-zag motion for now
        // TODO: improve and smoothen this later
        if (enemy.randomZigZagMotionTimer < specialEnemyRandomZigZagMotionInterval) {
            enemy.randomness = 0;
        } else {
            enemy.randomness = GetRandomValue(-10000, 10000);
            enemy.randomZigZagMotionTimer = 0.0f;
        }
        enemy.pos.x += (enemy.velocity.x + enemy.randomness) * dt;
        enemy.pos.y += enemy.velocity.y * dt;

        if (enemy.pos.x + enemy.dimensions.x / 2.0f < 0.0f ||
            enemy.pos.x - enemy.dimensions.x / 2.0f > (float)SCREEN_WIDTH ||
            enemy.pos.y + enemy.dimensions.y / 2.0f < 0.0f ||
            enemy.pos.y - enemy.dimensions.y / 2.0f > (float)SCREEN_HEIGHT) {
            enemy.active = false;
            queueSpecialEnemyReplacement();
        }
    }
}

void drawRegularEnemies() {
    for (const RegularEnemy& enemy : regularEnemies) {
        if (enemy.active) {
            // NOTE: source rect -> which portion of the texture to use
            // dest rect -> where & at what size to draw that portion on the screen

            // NOTE: Rectangle -> x, y, width, height
            Rectangle srcRect = {0.0f, 0.0f, (float)regularEnemyTexture.width,
                                 (float)regularEnemyTexture.height};
            Rectangle destRect = {enemy.pos.x, enemy.pos.y, enemy.dimensions.x, enemy.dimensions.y};
            Vector2 origin = {enemy.dimensions.x / 2.0f, enemy.dimensions.y / 2.0f};
            float rotation = 180.0f;

            DrawTexturePro(regularEnemyTexture, srcRect, destRect, origin, rotation, WHITE);
            if (enemy.lastDamageTakenTime >= 0.0f && GetTime() - enemy.lastDamageTakenTime <= 1.0) {
                const int barWidth = 30;
                const int barHeight = 4;
                const int barX = (int)(enemy.pos.x - barWidth / 2.0f);
                const int barY = (int)(enemy.pos.y - enemy.dimensions.y / 2.0f - barHeight - 4.0f);
                DrawRectangle(barX, barY, barWidth, barHeight, DARKGRAY);
                DrawRectangle(barX, barY, (int)(barWidth * (float)enemy.HP / regularEnemyHP),
                              barHeight, RED);
            }
        }
    }
}

void drawSpecialEnemies() {
    for (const SpecialEnemy& enemy : specialEnemies) {
        if (enemy.active) {
            Rectangle srcRect = {0.0f, 0.0f, (float)specialEnemyTexture.width,
                                 (float)specialEnemyTexture.height};
            Rectangle destRect = {enemy.pos.x, enemy.pos.y, enemy.dimensions.x, enemy.dimensions.y};
            Vector2 origin = {enemy.dimensions.x / 2.0f, enemy.dimensions.y / 2.0f};
            float rotation = 180.0f;

            DrawTexturePro(specialEnemyTexture, srcRect, destRect, origin, rotation, WHITE);
            if (enemy.lastDamageTakenTime >= 0.0f && GetTime() - enemy.lastDamageTakenTime <= 1.0) {
                const int barWidth = 30;
                const int barHeight = 4;
                const int barX = (int)(enemy.pos.x - barWidth / 2.0f);
                const int barY = (int)(enemy.pos.y - enemy.dimensions.y / 2.0f - barHeight - 4.0f);
                DrawRectangle(barX, barY, barWidth, barHeight, DARKGRAY);
                DrawRectangle(barX, barY, (int)(barWidth * (float)enemy.HP / specialEnemyHP),
                              barHeight, RED);
            }
        }
    }
}

// energy pickups

void drawEnergyPickups() {
    for (const EnergyPickup& pickup : energyPickups) {
        if (pickup.active) {
            DrawCircleV(pickup.pos, pickup.radius, BLUE);
        }
    }
}

void updateEnergyPickups() {
    const float dt = GetFrameTime();

    for (EnergyPickup& pickup : energyPickups) {
        if (!pickup.active) continue;

        pickup.timeRemaining -= dt;
        if (pickup.timeRemaining <= 0.0f) pickup.active = false;
    }
}
