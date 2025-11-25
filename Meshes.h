// Meshes.h
#pragma once
#include <glad/glad.h>
#include <vector>
#include "Shader.h"

// ================== Sphere mesh (сфера) ==================
// Тази структура държи всички OpenGL обекти, нужни за рисуване на сфера.
struct SphereMesh
{
    unsigned int vao = 0; // Vertex Array Object – описва формата на върховете
    unsigned int vbo = 0; // Vertex Buffer Object – пази самите върхове (позиция, нормали, UV)
    unsigned int ebo = 0; // Element Buffer Object – пази индексите (кои върхове образуват триъгълници)
    GLsizei indexCount = 0; // Колко индекса ще рисуваме (glDrawElements)
};

// Създава сфера по „сферични координати“ – разделяме я на stack-ове (хоризонтални пръстени)
// и sector-и (вертикални срезове). Резултатът е гладка сфера от триъгълници.
inline SphereMesh createSphere(unsigned int sectorCount, unsigned int stackCount)
{
    SphereMesh mesh;

    const float PI = 3.14159265359f; // π
    float radius = 0.5f;             // Радиусът на сферата (по-късно мащабираме с матрица)

    // Всеки връх има: позиция (3), нормала (3), текстурни координати (2) -> общо 8 float-а
    std::vector<float> vertices;
    std::vector<unsigned int> indices;

    // sectorStep – ъглова стъпка по дължина (от 0 до 2π)
    float sectorStep = 2.0f * PI / static_cast<float>(sectorCount);
    // stackStep – ъглова стъпка по ширина (от +π/2 до -π/2)
    float stackStep  = PI / static_cast<float>(stackCount);

    // Генерираме върховете на сферата
    // i – пръстените по ширина (stack), j – срезовете по дължина (sector)
    for (unsigned int i = 0; i <= stackCount; ++i)
    {
        // stackAngle = ъгъл спрямо екватора: започваме от +π/2 (северен полюс) до -π/2 (южен)
        float stackAngle = PI / 2.0f - i * stackStep;

        // xy е проекцията на радиуса върху равнината XY (радиус на текущия пръстен)
        float xy = radius * cosf(stackAngle);
        // z е височината на пръстена
        float z  = radius * sinf(stackAngle);

        // v – вертикалната текстурна координата (от 0 до 1 по височина)
        float v  = (float)i / (float)stackCount;

        for (unsigned int j = 0; j <= sectorCount; ++j)
        {
            // sectorAngle = ъгъл около оста Y (обикаля цял кръг)
            float sectorAngle = j * sectorStep;

            // x и y координати върху пръстена в равнината XY
            float x = xy * cosf(sectorAngle);
            float y = xy * sinf(sectorAngle);

            // u – хоризонтална текстурна координата (от 0 до 1 около сферата)
            float u = (float)j / (float)sectorCount;

            // --- Позиция ---
            vertices.push_back(x);
            vertices.push_back(y);
            vertices.push_back(z);

            // --- Нормала ---
            // За сфера нормалата сочи от центъра към повърхността -> просто нормализираме позицията
            float nx = x / radius;
            float ny = y / radius;
            float nz = z / radius;
            vertices.push_back(nx);
            vertices.push_back(ny);
            vertices.push_back(nz);

            // --- UV координати ---
            vertices.push_back(u);
            vertices.push_back(v);
        }
    }

    // Генериране на индекси за триъгълниците
    // Всеки малък четириъгълник между два пръстена го разделяме на 2 триъгълника
    for (unsigned int i = 0; i < stackCount; ++i)
    {
        unsigned int k1 = i * (sectorCount + 1);    // начало на текущия пръстен
        unsigned int k2 = k1 + sectorCount + 1;     // начало на следващия пръстен

        for (unsigned int j = 0; j < sectorCount; ++j, ++k1, ++k2)
        {
            // Триъгълник 1 (без горния пръстен)
            if (i != 0)
            {
                indices.push_back(k1);
                indices.push_back(k2);
                indices.push_back(k1 + 1);
            }

            // Триъгълник 2 (без долния пръстен)
            if (i != (stackCount - 1))
            {
                indices.push_back(k1 + 1);
                indices.push_back(k2);
                indices.push_back(k2 + 1);
            }
        }
    }

    // Брой индекси, които ще използваме в glDrawElements
    mesh.indexCount = static_cast<GLsizei>(indices.size());

    // Създаваме и пълним OpenGL обектите (VAO/VBO/EBO)
    glGenVertexArrays(1, &mesh.vao);
    glGenBuffers(1, &mesh.vbo);
    glGenBuffers(1, &mesh.ebo);

    glBindVertexArray(mesh.vao);

    // Пращаме върховете във VBO
    glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float),
                 vertices.data(), GL_STATIC_DRAW);

    // Пращаме индексите в EBO
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int),
                 indices.data(), GL_STATIC_DRAW);

    // layout(location = 0) в шейдъра – позиция (vec3)
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    // layout(location = 1) – нормала (vec3)
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);

    // layout(location = 2) – текстурни координати (vec2)
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(6 * sizeof(float)));
    glEnableVertexAttribArray(2);

    glBindVertexArray(0); // Разкачаме VAO, за да не го пипаме случайно другаде

    return mesh;
}

// ================== Orbit mesh (кръг за орбита) ==================
// Кръг в равнината XZ, който ползваме за визуализация на орбитите.
struct OrbitMesh
{
    unsigned int vao = 0; // VAO за орбитата
    unsigned int vbo = 0; // VBO за върховете по кръга
    GLsizei vertexCount = 0; // Колко точки има по орбитата
};

inline OrbitMesh createOrbitCircle(unsigned int segments)
{
    OrbitMesh mesh;
    std::vector<float> vertices;
    vertices.reserve(segments * 3); // всеки връх има 3 компоненти (x,y,z)

    const float PI = 3.14159265359f;
    // „segments“ определя колко „плътна“ ще бъде орбитата (повече сегменти = по-гладък кръг)
    for (unsigned int i = 0; i < segments; ++i)
    {
        float angle = 2.0f * PI * (float)i / (float)segments; // обикаляме от 0 до 2π
        vertices.push_back(std::cos(angle)); // x
        vertices.push_back(0.0f);            // y = 0, равнината XZ
        vertices.push_back(std::sin(angle)); // z
    }

    mesh.vertexCount = (GLsizei)segments;

    glGenVertexArrays(1, &mesh.vao);
    glGenBuffers(1, &mesh.vbo);

    glBindVertexArray(mesh.vao);
    glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float),
                 vertices.data(), GL_STATIC_DRAW);

    // layout(location = 0) – позиция (vec3)
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    glBindVertexArray(0);
    return mesh;
}

// ================== UI quad (2D правоъгълник в пиксели) ==================
// Правоъгълник в 2D, който рисуваме върху екрана за панела и бутоните.
struct UIQuad
{
    unsigned int vao = 0; // VAO за UI квадрата
    unsigned int vbo = 0; // VBO за върховете на квадрата
};

inline UIQuad createUIQuad()
{
    UIQuad q;
    glGenVertexArrays(1, &q.vao);
    glGenBuffers(1, &q.vbo);

    glBindVertexArray(q.vao);
    glBindBuffer(GL_ARRAY_BUFFER, q.vbo);

    // Задаваме размер за 6 върха * 2 float-а (x, y) = 12 float-а.
    // Данните ще се променят динамично при рисуване (GL_DYNAMIC_DRAW).
    glBufferData(GL_ARRAY_BUFFER, 12 * sizeof(float), nullptr, GL_DYNAMIC_DRAW);

    // layout(location = 0) – 2D позиция (x,y) в пиксели
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    glBindVertexArray(0);
    return q;
}

// Рисуване на UI правоъгълник в екранни координати (пиксели).
// (x,y) – горен ляв ъгъл на правоъгълника, w/h – ширина и височина.
inline void drawUIQuad(const UIQuad& q, const Shader& uiShader,
                       float x, float y, float w, float h,
                       int screenW, int screenH,
                       float r, float g, float b, float a)
{
    uiShader.use();
    // Подаваме текущите размери на екрана, за да ги преобразуваме в NDC в шейдъра
    uiShader.setVec2("uScreenSize", (float)screenW, (float)screenH);
    uiShader.setVec3("uColor", r, g, b); // цвят на правоъгълника
    uiShader.setFloat("uAlpha", a);      // прозрачност

    // Масив с 6 върха (2 триъгълника), дефинирани в пиксели
    float verts[12] =
    {
        x,     y,
        x + w, y,
        x + w, y + h,

        x,     y,
        x + w, y + h,
        x,     y + h
    };

    glBindVertexArray(q.vao);
    glBindBuffer(GL_ARRAY_BUFFER, q.vbo);
    // Обновяваме позициите на върховете всеки кадър според панела/бутона
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
}

// ================== Background quad (fullscreen фон) ==================
// Квадрат от -1 до 1, покрива целия екран, върху който слагаме фонова текстура.
struct BackgroundQuad
{
    unsigned int vao = 0; // VAO за фона
    unsigned int vbo = 0; // VBO за върховете
    unsigned int ebo = 0; // EBO за индексите
};

inline BackgroundQuad createBackgroundQuad()
{
    BackgroundQuad q;

    // Върхове: позиция (x,y) в NDC и текстурни координати (u,v)
    float verts[] = {
        //  x,    y,    u,   v
        -1.f, -1.f,  0.f, 0.f, // долу ляво
         1.f, -1.f,  1.f, 0.f, // долу дясно
         1.f,  1.f,  1.f, 1.f, // горе дясно
        -1.f,  1.f,  0.f, 1.f  // горе ляво
    };

    // Два триъгълника, които покриват целия екран: (0,1,2) и (0,2,3)
    unsigned int inds[] = { 0, 1, 2, 0, 2, 3 };

    glGenVertexArrays(1, &q.vao);
    glGenBuffers(1, &q.vbo);
    glGenBuffers(1, &q.ebo);

    glBindVertexArray(q.vao);

    glBindBuffer(GL_ARRAY_BUFFER, q.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, q.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(inds), inds, GL_STATIC_DRAW);

    // layout(location = 0) – позиция (vec2)
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    // layout(location = 1) – текстурни координати (vec2)
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(1);

    glBindVertexArray(0);
    return q;
}

// ================== Particle mesh (мрежа за частици) ==================
// Една частица = позиция (3), цвят (3), lifeNorm (1) -> 7 float-а на частица.
struct ParticleMesh
{
    unsigned int vao = 0; // VAO за частиците
    unsigned int vbo = 0; // VBO, в който всеки кадър качваме позициите/цвета/живота
};

inline ParticleMesh createParticleMesh()
{
    ParticleMesh pm;
    glGenVertexArrays(1, &pm.vao);
    glGenBuffers(1, &pm.vbo);

    glBindVertexArray(pm.vao);
    glBindBuffer(GL_ARRAY_BUFFER, pm.vbo);

    // Засега заделяме малко място. Реалните данни се качват всеки кадър с glBufferData.
    glBufferData(GL_ARRAY_BUFFER, 1, nullptr, GL_DYNAMIC_DRAW);

    // layout(location = 0) – позиция (vec3)
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    // layout(location = 1) – цвят (vec3)
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);

    // layout(location = 2) – нормализиран живот (float 0..1)
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)(6 * sizeof(float)));
    glEnableVertexAttribArray(2);

    glBindVertexArray(0);
    return pm;
}
