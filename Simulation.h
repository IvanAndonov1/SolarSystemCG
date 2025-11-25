#pragma once
#include <string>
#include <vector>
#include <glm/glm.hpp>

// Структура Planet – описва една планета в симулацията
struct Planet
{
    std::string name;        // Име на планетата (напр. "Earth")

    float orbitRadius;       // Радиус на орбитата (разстояние от „слънцето“ в нашата сцена)
    float orbitSpeed;        // Ъглова скорост на обикаляне около центъра (рад/сек или относителна единица)
    float scale;             // Скала (размер) на сферата, която рисуваме за тази планета

    glm::vec3 color;         // Базов цвят на планетата (използва се, ако няма текстура или за модулация)

    float selfRotationSpeed; // Скорост на собствено въртене около оста си
    float inclinationDeg;    // Наклон на орбиталната равнина (в градуси)
    bool  alive = true;      // Флаг дали планетата още съществува (false след удар/разрушаване)

    // Параметри за пръстени около планетата (примерно като при Сатурн)
    bool  hasRing = false;   // Дали планетата има пръстен
    float ringInner = 0.0f;  // Вътрешен радиус на пръстена
    float ringOuter = 0.0f;  // Външен радиус на пръстена
    float ringTiltDeg = 0.0f;// Наклон на пръстена (в градуси)

    // Параметри за Луна около планетата
    bool  hasMoon = false;       // Дали планетата има луна
    float moonOrbitRadius = 0.0f;// Радиус на орбитата на луната около планетата
    float moonOrbitSpeed  = 0.0f;// Скорост на обикаляне на луната (ако решим да я ползваме отделно)
    float moonScale       = 0.0f;// Размер на луната

    float orbitEccentricity   = 0.0f; // Ексцентрицитет на орбитата (0 = кръгова, >0 = елиптична)
    float moonOrbitMultiplier = 0.0f; // С множителя свързваме ъгъла на луната с ъгъла на планетата
};

// Структура Asteroid – описва астероид, който се изстрелва към планета
struct Asteroid
{
    glm::vec3 position;      // Текуща позиция в световното пространство
    glm::vec3 velocity;      // Текуща скорост (посока + големина)
    float     scale;         // Размер на астероида (скала на сферата)
    bool      active = true; // Дали астероидът е активен (ако е false – не се обновява/рисува)

    int   targetIndex = -1;  // Индекс на целевата планета в масива с планети (-1 = няма цел)
    float speed = 3.0f;      // Базова скорост, с която се движи към целта
};

// Структура Particle – частица от „фрагментите“ при разрушаване на планета
struct Particle
{
    glm::vec3 pos;       // Позиция на частицата
    glm::vec3 vel;       // Скорост на частицата
    glm::vec3 color;     // Цвят на частицата (използва се в шейдъра)
    float life;          // Оставащ живот (в секунди)
    float maxLife;       // Максимален живот – ползва се за нормализиране (life / maxLife)
    float size;          // Размер на точката (gl_PointSize)
    bool active = true;  // Дали частицата е активна (ако е изтекъл животът – става false)
};

// Структура Shockwave – разширяваща се орбитална вълна (пръстен) при удар
struct Shockwave
{
    glm::vec3 pos;           // Център на shockwave-а (обикновено позицията на планетата при удар)
    float radius = 0.0f;     // Текущ радиус на вълната
    float maxRadius = 1.0f;  // Максимален радиус, до който ще се разшири
    float life = 1.0f;       // Оставащ живот (в секунди)
    float maxLife = 1.0f;    // Максимален живот – за нормализиране на алфа, цвят и т.н.
    float inclinationDeg = 0.0f; // Наклон на вълната (равнината на пръстена), в градуси
    bool active = true;      // Дали все още се рисува (ако life <= 0 → false)
};

// Глобални контейнери декларирани като extern – дефинирани са в Simulation.cpp
extern std::vector<Particle>   gParticles;   // Всички активни частици в сцената
extern std::vector<Shockwave>  gShockwaves;  // Всички активни shockwave вълни

// Създава частици при разрушаване на планета (извиква се при удар)
void spawnDisintegrationParticles(const Planet& p, const glm::vec3& planetPos);

// Обновява всички частици – движение, затихване, премахване на „умрелите“
void updateParticles(float dt);

// Създава нов shockwave в центъра на планетата при удар
void spawnShockwave(const Planet& p, const glm::vec3& pos);

// Обновява всички shockwave вълни – радиус, живот и активност
void updateShockwaves(float dt);
