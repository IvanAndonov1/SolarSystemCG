// Simulation.cpp
#include "Simulation.h"
#include "Utils.h"
#include <cmath>

// Глобален вектор с частици (фрагменти от планетата при разрушение)
std::vector<Particle>  gParticles;
// Глобален вектор със shockwave вълни (разширяващи се пръстени при удар)
std::vector<Shockwave> gShockwaves;

// Създава „облак“ от частици при разрушаване на планета
void spawnDisintegrationParticles(const Planet& p, const glm::vec3& planetPos)
{
    const int count = 260;                 // брой частици
    float baseSpeed = 1.4f + p.scale * 9.0f; // базова скорост – зависи от размера на планетата
    float radius    = 0.5f * p.scale;      // максимум начално отместване от центъра

    for (int i = 0; i < count; ++i)
    {
        // Генерираме случайна посока в 3D с помощта на сферични координати
        float theta = randf(0.0f, 2.0f * 3.1415926f); // ъгъл около оста Y
        float phi   = acosf(randf(-1.0f, 1.0f));      // „височина“ на вектора

        glm::vec3 dir(
            sinf(phi) * cosf(theta),
            cosf(phi),
            sinf(phi) * sinf(theta)
        );
        dir = glm::normalize(dir); // нормализиране – да е единичен вектор

        // Тангенциална посока – за да разпръснем частиците по-широко (не само радиално)
        glm::vec3 tangent = glm::cross(dir, glm::vec3(0,1,0));
        if (glm::length(tangent) < 0.001f)
            tangent = glm::cross(dir, glm::vec3(1,0,0));
        tangent = glm::normalize(tangent);

        Particle pt;

        // Начална позиция – около планетата, в посока dir, в радиус [0, radius]
        pt.pos = planetPos + dir * randf(0.0f, radius);

        // Основна скорост – навън от планетата
        pt.vel = dir * randf(baseSpeed * 0.9f, baseSpeed * 2.2f);
        // Добавяме и странична компонента за смесване – да не излитат в идеална сфера
        pt.vel += tangent * randf(-baseSpeed * 0.8f, baseSpeed * 0.8f);

        // Цвят на частицата – около цвета на планетата, с малка вариация
        pt.color = p.color * randf(0.8f, 1.25f);

        // Продължителност на живота на частицата – в секунди
        pt.maxLife = randf(3.5f, 6.0f);
        pt.life    = pt.maxLife;

        // Размер на точката (използва се в шейдъра като gl_PointSize)
        pt.size = randf(2.5f, 7.0f);
        pt.active = true;

        // Добавяме частицата към глобалния контейнер
        gParticles.push_back(pt);
    }
}

// Обновява всички частици – движение, затихване и „умиране“ във времето
void updateParticles(float dt)
{
    for (auto& pt : gParticles)
    {
        if (!pt.active) continue;

        // Нова позиция = стара позиция + скорост * време
        pt.pos += pt.vel * dt;

        // Леко намаляване на скоростта (демпфиране), за да не летят безкрайно бързо
        pt.vel *= 0.995f;

        // Намаляваме оставащия живот
        pt.life -= dt;
        if (pt.life <= 0.0f)
            pt.active = false; // частицата вече не се рисува
    }
}

// Създава една shockwave вълна при удар в планета
void spawnShockwave(const Planet& p, const glm::vec3& pos)
{
    Shockwave s;
    s.pos = pos;                            // център на вълната – позицията на планетата
    s.radius = p.scale * 0.7f;              // начален радиус, зависи от размера на планетата
    s.maxRadius = p.scale * 12.0f + 1.5f;   // максимален радиус, до който ще се разшири
    s.maxLife = 1.8f;                       // общ живот на вълната (секунди)
    s.life = s.maxLife;                     // текущ живот = максимален в началото
    s.inclinationDeg = p.inclinationDeg;    // наклон – същият като на орбитата на планетата
    s.active = true;

    gShockwaves.push_back(s);
}

// Обновява всички shockwave вълни – радиус и живот
void updateShockwaves(float dt)
{
    for (auto& s : gShockwaves)
    {
        if (!s.active) continue;

        // Увеличаваме радиуса – плавно към maxRadius,
        // като скоростта зависи от dt и общия живот
        s.radius = s.radius + (s.maxRadius - s.radius) * (dt / s.maxLife * 1.4f);

        // Намаляваме оставащия живот
        s.life -= dt;
        if (s.life <= 0.0f)
            s.active = false; // спира да се рисува
    }
}
