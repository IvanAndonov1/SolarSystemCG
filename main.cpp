// main.cpp
// Главният файл на проекта.
// Тук се:
//  - инициализират GLFW / GLAD / OpenGL контекстът
//  - зареждат шейдърите, текстурите и мешовете
//  - създават се планетите, астероидите и ефектите
//  - изпълнява се основният рендер цикъл (input -> update -> render)

#include <iostream>
#include <vector>
#include <cmath>
#include <string>
#include <cstdlib>
#include <ctime>

#include <glad/glad.h>          // Зареждане на OpenGL функции
#include <GLFW/glfw3.h>         // Създаване на прозорец и обработка на вход

#include <glm/glm.hpp>          // Векторна и матрична математика
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "Utils.h"              // Помощни функции clampf, randf
#include "Shader.h"             // Обвивка над OpenGL шейдър програма
#include "Texture.h"            // Зареждане на текстури
#include "Meshes.h"             // Всички мешове (сфера, орбитa, UI, частици)
#include "Simulation.h"         // Структури Planet, Asteroid, Particle, Shockwave + функции

// -----------------------------------------------------------------------------
// ГЛОБАЛНИ ПАРАМЕТРИ ЗА КАМЕРА И СКОРОСТИ
// -----------------------------------------------------------------------------

// gAspect – текущото съотношение ширина/височина на прозореца.
// Използва се при създаването на перспективната матрица.
float gAspect = 1280.0f / 720.0f;

// gZoom – фактор за приближаване/отдалечаване на камерата.
// Стойност 1.0 е базова, по-голямо значи камерата е по-далеч.
float gZoom   = 1.0f;

// Множители за скоростта на орбитите и астероидите.
// Те се управляват от UI слайдерите.
float gOrbitSpeedFactor    = 1.0f;
float gAsteroidSpeedFactor = 1.0f;

// gDestroyedCount – броячи на унищожени планети.
// Може да се използва за статистика или бъдещ UI.
int   gDestroyedCount      = 0;

// -----------------------------------------------------------------------------
// КАМЕРА – орбитален тип (обикаля около центъра)
// -----------------------------------------------------------------------------

// gCamAzimuthDeg – азимутален ъгъл (завъртане около Y)
// gCamElevationDeg – ъгъл на повдигане (наклон нагоре/надолу)
float  gCamAzimuthDeg   = 90.0f;
float  gCamElevationDeg = 22.0f;

// gPrevMouseRight – помни дали в предишния кадър десният бутон е бил натиснат.
// Използва се за да разберем кога драгването започва.
bool   gPrevMouseRight  = false;

// gPrevMouseX/Y – последната позиция на мишката при drag.
// От тези стойности взимаме разликата и въртим камерата.
double gPrevMouseX      = 0.0;
double gPrevMouseY      = 0.0;

// -----------------------------------------------------------------------------
// АСТЕРОИДИ И ВХОД
// -----------------------------------------------------------------------------

// Списък с всички създадени астероиди.
std::vector<Asteroid> gAsteroids;

// gSpawnKeyPrev – помни предишното състояние на клавиша F.
// Използва се за edge detection (реагираме само при преход RELEASE -> PRESS).
bool  gSpawnKeyPrev        = false;

// gLastTime – време от предишния кадър (в секунди).
// Използва се за изчисляване на dt (delta time).
float gLastTime            = 0.0f;

// gSelectedPlanetIndex – индекс на планетата, която е текущо избрана от UI панела.
// Към нея се насочват новите астероиди.
int   gSelectedPlanetIndex = 0;

// gPrevMouseLeft – помни дали левият бутон е бил натиснат в предишния кадър.
// Използва се за да засечем единичен клик по бутон, а не задържане.
bool  gPrevMouseLeft       = false;

// -----------------------------------------------------------------------------
// ПОМОЩНИ ФУНКЦИИ ЗА ОРБИТА
// -----------------------------------------------------------------------------

// getOrbitAngle – връща текущия орбитален ъгъл на планетата (в радиани)
// за даден момент от време timeSec.
//
// math: angle = time * orbitSpeed * глобален множител
inline float getOrbitAngle(const Planet& p, float timeSec)
{
    return timeSec * p.orbitSpeed * gOrbitSpeedFactor;
}

// getPlanetPos – изчислява 3D позиция на планетата по елиптична орбита.
// Орбитата се описва като елипса в XZ-плоскостта с голяма полуос a и малка полуос b.
// Добавяме ексцентричност (e), така че фокусът (Слънцето) да не е в центъра.
// Накрая накланяме орбитата според inclinationDeg.
glm::vec3 getPlanetPos(const Planet& p, float timeSec)
{
    float a = p.orbitRadius;                           // голяма полуос (разстояние от Слънцето)
    float e = clampf(p.orbitEccentricity, 0.0f, 0.95f); // ексцентричност (колко е „издължена“ елипсата)
    float b = a * std::sqrt(1.0f - e * e);             // малка полуос по формулата b = a * sqrt(1 - e^2)

    float ang = getOrbitAngle(p, timeSec);             // текущ орбитален ъгъл

    // Позиция в елипса в XZ-плоскостта.
    // x е изместено с -a*e, за да бъде Слънцето във фокус, а не в центъра.
    glm::vec3 pos(
        a * (std::cos(ang) - e),
        0.0f,
        b * std::sin(ang)
    );

    // Наклон на орбитата около X-оста (inclination).
    float incRad = glm::radians(p.inclinationDeg);
    glm::mat4 tilt = glm::rotate(glm::mat4(1.0f), incRad, glm::vec3(1,0,0));
    pos = glm::vec3(tilt * glm::vec4(pos, 1.0f));

    return pos;
}

// -----------------------------------------------------------------------------
// CALLBACK-и към GLFW – библиотеката ги вика автоматично при събития
// -----------------------------------------------------------------------------

// framebuffer_size_callback – извиква се когато прозорецът промени размер.
// Обновява viewport-а и съотношението ширина/височина.
void framebuffer_size_callback(GLFWwindow* window, int width, int height)
{
    glViewport(0, 0, width, height);
    if (height != 0)
        gAspect = (float)width / (float)height;
}

// scroll_callback – извиква се при скрол на мишката.
// Използваме го за zoom in/out – променяме gZoom.
void scroll_callback(GLFWwindow* window, double xoffset, double yoffset)
{
    float zoomSpeed = 0.1f;
    // Увеличаваме/намаляваме gZoom в зависимост от посоката на скрола.
    gZoom *= (1.0f - zoomSpeed * (float)yoffset);

    // Ограничаваме минимален и максимален zoom, за да не се „счупи“ перспективата.
    if (gZoom < 0.5f) gZoom = 0.5f;
    if (gZoom > 4.0f) gZoom = 4.0f;
}

// -----------------------------------------------------------------------------
// MAIN – стартова точка на програмата
// -----------------------------------------------------------------------------

int main()
{
    // Инициализираме генератор за случайни числа – ще се използва за посоките
    // и живота на частиците при разрушаване на планета.
    srand((unsigned int)time(nullptr));

    // 1) ИНИЦИАЛИЗАЦИЯ НА GLFW
    if (!glfwInit())
    {
        std::cerr << "Failed to initialize GLFW\n";
        return -1;
    }

    // Задаваме версия на OpenGL: 3.3 Core Profile (модерен, без legacy функции).
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

#ifdef _WIN32
    // За съвместимост при някои драйвери на Windows.
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

    // 2) СЪЗДАВАНЕ НА ПРОЗОРЕЦ И OPENGL КОНТЕКСТ
    GLFWwindow* window = glfwCreateWindow(1280, 720, "Orbital Collision Simulator", nullptr, nullptr);
    if (!window)
    {
        std::cerr << "Failed to create GLFW window\n";
        glfwTerminate();
        return -1;
    }

    // Правим този прозорец „активен“ за OpenGL.
    glfwMakeContextCurrent(window);

    // Регистрираме callback-и за resize и scroll.
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSetScrollCallback(window, scroll_callback);

    // 3) ИНИЦИАЛИЗАЦИЯ НА GLAD – зарежда указатели към OpenGL функциите.
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        std::cerr << "Failed to initialize GLAD\n";
        return -1;
    }

    // Включваме дълбочинния буфер (depth test), за да не се виждат
    // обекти зад други.
    glEnable(GL_DEPTH_TEST);

    // Настройки на изходния viewport и aspect ratio.
    int width, height;
    glfwGetFramebufferSize(window, &width, &height);
    glViewport(0, 0, width, height);
    if (height != 0)
        gAspect = (float)width / (float)height;

    // Запомняме текущото време – ще го ползваме като „предишен кадър“.
    gLastTime = (float)glfwGetTime();

    // -------------------------------------------------------------------------
    // GLSL ШЕЙДЪР ИЗТОЧНИЦИ
    // Всеки const char* съдържа текст на shader програма.
    // OpenGL по-късно ги компилира и линква чрез класа Shader.
    // -------------------------------------------------------------------------

    // planetVertexSrc / planetFragmentSrc – отговарят за рисуването на
    // всички сферични тела: Слънце, планети, луна, астероиди.
    // Реализират базово Phong/Blinn осветление + gamma корекция.

    const char* planetVertexSrc = R"(#version 330 core
layout (location = 0) in vec3 aPos;       // входна позиция на върха
layout (location = 1) in vec3 aNormal;    // нормала на върха (за осветление)
layout (location = 2) in vec2 aTexCoord;  // текстурни координати

uniform mat4 uMVP;    // матрица: Projection * View * Model
uniform mat4 uModel;  // само Model, за да изчислим правилно нормалите

out vec3 FragPos;     // позиция във world space – за осветление
out vec3 Normal;      // трансформирана нормала
out vec2 TexCoord;    // текстурни координати, подаваме към фрагментния шейдър

void main()
{
    vec4 worldPos = uModel * vec4(aPos, 1.0);
    FragPos = worldPos.xyz;
    Normal = mat3(transpose(inverse(uModel))) * aNormal; // коригиране на нормала при скалиране
    TexCoord = aTexCoord;
    gl_Position = uMVP * vec4(aPos, 1.0);
}
)";

    const char* planetFragmentSrc = R"(#version 330 core
out vec4 FragColor;

in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoord;

// Базов цвят (ако няма текстура)
uniform vec3 uColor;
// Текстура за планетата / астероида
uniform sampler2D uTexture;
uniform bool uUseTexture;

// Параметри за осветление
uniform vec3 uViewPos;
uniform vec3 uLightPos;
uniform vec3 uLightColor;

// Материални параметри
uniform float uAmbientStrength;
uniform float uSpecularStrength;
uniform float uShininess;

void main()
{
    vec3 norm = normalize(Normal);

    // Амбиентна компонента
    vec3 ambient = uAmbientStrength * uLightColor;

    // Дифузна компонента (Lambert)
    vec3 lightDir = normalize(uLightPos - FragPos);
    float diff = max(dot(norm, lightDir), 0.0);
    vec3 diffuse = diff * uLightColor;

    // Спекуларна компонента (Blinn-Phong)
    vec3 viewDir = normalize(uViewPos - FragPos);
    vec3 halfwayDir = normalize(lightDir + viewDir);
    float spec = pow(max(dot(norm, halfwayDir), 0.0), uShininess);
    vec3 specular = uSpecularStrength * spec * uLightColor;

    // Избор: текстура или плътен цвят
    vec3 baseColor = uUseTexture ? texture(uTexture, TexCoord).rgb : uColor;
    vec3 lighting = (ambient + diffuse + specular) * baseColor;

    // Gamma корекция (симулира реален монитор)
    float gamma = 2.2;
    vec3 gammaCorrected = pow(lighting, vec3(1.0 / gamma));
    FragColor = vec4(gammaCorrected, 1.0);
}
)";

    // orbitVertexSrc / orbitFragmentSrc – рисуват линиите, които показват орбитите
    // и също се ползват за shockwave пръстените (с различни параметри).

    const char* orbitVertexSrc = R"(#version 330 core
layout (location = 0) in vec3 aPos;

uniform mat4 uMVP;
uniform float uRadiusX;
uniform float uRadiusZ;
uniform float uEccentricity;
uniform float uInclinationDeg;

void main()
{
    // Превръщаме единичната окръжност (aPos) в елипса с радиуси uRadiusX/uRadiusZ
    vec3 pos = vec3(aPos.x * uRadiusX, 0.0, aPos.z * uRadiusZ);
    // Изместваме по X, така че Слънцето да бъде във фокуса, а не в центъра.
    pos.x -= uRadiusX * uEccentricity;

    // Наклон на орбитата (inclination)
    float inc = radians(uInclinationDeg);
    mat3 tilt = mat3(
        1, 0, 0,
        0, cos(inc), -sin(inc),
        0, sin(inc),  cos(inc)
    );
    pos = tilt * pos;

    gl_Position = uMVP * vec4(pos, 1.0);
}
)";

    const char* orbitFragmentSrc = R"(#version 330 core
out vec4 FragColor;
uniform vec3 uColor;
void main()
{
    FragColor = vec4(uColor, 1.0);
}
)";

    // uiVertexSrc / uiFragmentSrc – рисуват 2D правоъгълници върху екрана
    // (панел, бутони, слайдери). Работим в пикселни координати и ги
    // трансформираме до NDC (-1..1).

    const char* uiVertexSrc = R"(#version 330 core
layout (location = 0) in vec2 aPos;
uniform vec2 uScreenSize;
void main()
{
    // Преобразуваме от пикселни координати към Normalized Device Coordinates (-1..1).
    vec2 ndc = aPos / uScreenSize * 2.0 - 1.0;
    ndc.y = -ndc.y; // обръщаме Y, защото OpenGL координатите по Y са нагоре
    gl_Position = vec4(ndc, 0.0, 1.0);
}
)";

    const char* uiFragmentSrc = R"(#version 330 core
out vec4 FragColor;
uniform vec3 uColor;
uniform float uAlpha;
void main()
{
    FragColor = vec4(uColor, uAlpha);
}
)";

    // bgVertexSrc / bgFragmentSrc – fullscreen quad с текстура space.jpg.
    // Това дава „звезден фон“ зад слънчевата система.

    const char* bgVertexSrc = R"(#version 330 core
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec2 aUV;
out vec2 TexCoord;
void main()
{
    TexCoord = aUV;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)";

    const char* bgFragmentSrc = R"(#version 330 core
out vec4 FragColor;
in vec2 TexCoord;
uniform sampler2D uBackground;
void main()
{
    FragColor = texture(uBackground, TexCoord);
}
)";

    // particleVertexSrc / particleFragmentSrc – рисуват частиците като gl_Point:
    // малки блестящи точки, които се разпръскват при разрушаване.

    const char* particleVertexSrc = R"(#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aColor;
layout(location=2) in float aLife;

uniform mat4 uVP;

out vec3 vColor;
out float vLife;

void main()
{
    vColor = aColor;
    vLife  = aLife;
    gl_Position = uVP * vec4(aPos, 1.0);
    gl_PointSize = mix(6.0, 1.5, 1.0 - vLife); // по-близо до „раждането“ е по-голяма точка
}
)";

    const char* particleFragmentSrc = R"(#version 330 core
in vec3 vColor;
in float vLife;
out vec4 FragColor;

void main()
{
    float alpha = vLife;                          // колкото по-малко life, толкова по-прозрачна
    vec3 color = vColor * (0.6 + 0.6 * vLife);    // леко усилване към началото
    FragColor = vec4(color, alpha);
}
)";

    // -------------------------------------------------------------------------
    // СЪЗДАВАНЕ НА SHADER ОБЕКТИ (компилация + линкване на GLSL кода)
    // -------------------------------------------------------------------------
    Shader planetShader(planetVertexSrc, planetFragmentSrc);
    Shader orbitShader(orbitVertexSrc, orbitFragmentSrc);
    Shader uiShader(uiVertexSrc, uiFragmentSrc);
    Shader bgShader(bgVertexSrc, bgFragmentSrc);
    Shader particleShader(particleVertexSrc, particleFragmentSrc);

    // Настройваме кой texture unit да използва всеки шейдър (uTexture = 0, uBackground = 0).
    planetShader.use();
    planetShader.setInt("uTexture", 0);
    bgShader.use();
    bgShader.setInt("uBackground", 0);

    // -------------------------------------------------------------------------
    // СЪЗДАВАНЕ НА МЕШОВЕ (геометрия)
    // -------------------------------------------------------------------------

    // Сфера – една геометрия, която се използва и за Слънцето, планетите, луната, астероидите.
    SphereMesh     sphere        = createSphere(40, 20);

    // Единична окръжност в XZ-плоскостта – използва се за орбити и shockwave.
    OrbitMesh      orbit         = createOrbitCircle(256);

    // 2D quad – използва се за всички UI правоъгълници.
    UIQuad         uiQuad        = createUIQuad();

    // Fullscreen quad – за фона (space.jpg).
    BackgroundQuad bgQuad        = createBackgroundQuad();

    // Mesh за частиците – тук държим буфера за точките.
    ParticleMesh   particlesMesh = createParticleMesh();

    // -------------------------------------------------------------------------
    // ДЕФИНИРАНЕ НА СЛЪНЦЕТО И ПЛАНЕТИТЕ
    // -------------------------------------------------------------------------

    float sunScale              = 1.0f;  // мащаб на сферата за Слънцето
    float sunSelfRotationSpeed  = 0.4f;  // скорост на собственото въртене

    // Вектор от планети – всеки Planet съдържа параметри за орбита, наклон, цвят, размер и т.н.
    std::vector<Planet> planets =
    {
        // name      orbitR orbitSp scale  color                        selfRot incDeg
        // alive hasRing ringIn ringOut ringTilt hasMoon moonR moonSp moonScale  ecc    moonMult
        { "Mercury", 1.2f, 2.2f, 0.12f, glm::vec3(0.75f),              4.0f, 7.0f,
          true, false, 0,0,0, false, 0,0,0, 0.205f, 0.0f },

        { "Venus",   1.7f, 1.7f, 0.18f, glm::vec3(0.95f,0.7f,0.3f),    3.2f, 3.4f,
          true, false, 0,0,0, false, 0,0,0, 0.007f, 0.0f },

        { "Earth",   2.2f, 1.3f, 0.20f, glm::vec3(0.3f,0.6f,1.0f),     5.0f, 0.0f,
          true, false, 0,0,0, true, 0.45f, 0.0f, 0.06f, 0.017f, 13.0f },

        { "Mars",    2.8f, 1.1f, 0.16f, glm::vec3(0.95f,0.3f,0.2f),    4.5f, 1.85f,
          true, false, 0,0,0, false, 0,0,0, 0.093f, 0.0f }
    };

    // -------------------------------------------------------------------------
    // ЗАРЕЖДАНЕ НА ТЕКСТУРИ
    // -------------------------------------------------------------------------

    Texture texSun        = loadTexture("sun.jpg");
    Texture texP1         = loadTexture("planet1.jpg");
    Texture texP2         = loadTexture("planet2.jpg");
    Texture texP3         = loadTexture("planet3.jpg");
    Texture texP4         = loadTexture("planet4.jpg");
    Texture texAsteroid   = loadTexture("asteroid.jpg");
    Texture texBackground = loadTexture("space.jpg");

    // Списък от текстури за планетите по индекс
    std::vector<Texture> planetTextures = { texP1, texP2, texP3, texP4 };

    // Граници на слайдерите за скорост на орбита и астероиди
    const float orbitMin    = 0.2f, orbitMax    = 3.0f;
    const float asteroidMin = 0.2f, asteroidMax = 3.0f;

    // -------------------------------------------------------------------------
    // ГЛАВЕН РЕНДЕР ЦИКЪЛ
    // while (!glfwWindowShouldClose(window)) – докато прозорецът е отворен
    // -------------------------------------------------------------------------

    while (!glfwWindowShouldClose(window))
    {
        // ---------------------------------------------------------------------
        // 1) TIME / INPUT
        // ---------------------------------------------------------------------

        // Текущо време (секунди от старта на програмата)
        float currentTime = (float)glfwGetTime();
        // dt – разлика между текущия и предишния кадър.
        float dt = currentTime - gLastTime;
        // Ограничаваме твърде големи скокове (ако програмата е паузирала).
        if (dt > 0.1f) dt = 0.1f;
        gLastTime = currentTime;

        // Затваряне с ESC
        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
            glfwSetWindowShouldClose(window, true);

        // Обновяване на размер и aspect ratio (ако прозорецът е бил resize-нат)
        glfwGetFramebufferSize(window, &width, &height);
        if (height != 0)
            gAspect = (float)width / (float)height;

        // Позиция и бутони на мишката
        double mouseX, mouseY;
        glfwGetCursorPos(window, &mouseX, &mouseY);
        int mouseLeft  = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT);
        int mouseRight = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT);

        // ---------------------------------------------------------------------
        // 2) КАМЕРА – орбитално въртене с десен бутон на мишката
        // ---------------------------------------------------------------------
        if (mouseRight == GLFW_PRESS)
        {
            if (!gPrevMouseRight)
            {
                // Първи кадър при задържане на десния бутон – запомняме позицията.
                gPrevMouseX = mouseX;
                gPrevMouseY = mouseY;
            }

            // Разлика в позицията на мишката от предишния кадър
            double dx = mouseX - gPrevMouseX;
            double dy = mouseY - gPrevMouseY;
            gPrevMouseX = mouseX;
            gPrevMouseY = mouseY;

            const float sens = 0.15f;       // чувствителност на завъртане
            gCamAzimuthDeg   += (float)dx * sens;        // хоризонтално завъртане
            gCamElevationDeg += (float)(-dy) * sens;     // вертикално завъртане

            // Ограничаваме наклона да не мине през полюсите.
            gCamElevationDeg = clampf(gCamElevationDeg, -85.0f, 85.0f);
        }
        gPrevMouseRight = (mouseRight == GLFW_PRESS);

        // ---------------------------------------------------------------------
        // 3) UI ПАНЕЛ – геометрия и hitbox-и за бутони/слайдери
        // ---------------------------------------------------------------------

        // Позиция и размер на десния панел
        float panelWidth    = 220.0f;
        float panelX        = (float)width - panelWidth;

        // Параметри на бутоните за избор на планета
        float buttonHeight  = 40.0f;
        float buttonMargin  = 10.0f;
        float buttonX       = panelX + 10.0f;
        float buttonYStart  = 20.0f;
        float buttonW       = panelWidth - 20.0f;

        // Параметри на слайдерите
        float sliderW       = panelWidth - 20.0f;
        float sliderH       = 20.0f;
        float sliderX       = panelX + 10.0f;

        // Y позиция на първия слайдер – малко под бутоните
        float slidersStartY = buttonYStart
            + (float)planets.size() * (buttonHeight + buttonMargin)
            + 30.0f;

        // Флаг: току-що е натиснат левия бутон (за да засечем единичен клик).
        bool mouseJustPressed = (mouseLeft == GLFW_PRESS && !gPrevMouseLeft);

        // Избор на планета чрез клик върху бутон в панела.
        if (mouseJustPressed)
        {
            for (size_t i = 0; i < planets.size(); ++i)
            {
                float by = buttonYStart + i * (buttonHeight + buttonMargin);
                if (mouseX >= buttonX && mouseX <= buttonX + buttonW &&
                    mouseY >= by && mouseY <= by + buttonHeight)
                {
                    gSelectedPlanetIndex = (int)i; // запазваме избраната планета
                }
            }
        }

        // Движение на слайдерите при задържан ляв бутон.
        if (mouseLeft == GLFW_PRESS)
        {
            // Слайдер за орбиталната скорост
            float orbitSliderY = slidersStartY;
            if (mouseX >= sliderX && mouseX <= sliderX + sliderW &&
                mouseY >= orbitSliderY && mouseY <= orbitSliderY + sliderH)
            {
                float t = (float)(mouseX - sliderX) / sliderW; // нормализиран [0..1]
                t = clampf(t, 0.0f, 1.0f);
                gOrbitSpeedFactor = orbitMin + t * (orbitMax - orbitMin);
            }

            // Слайдер за скоростта на астероидите
            float asteroidSliderY = slidersStartY + sliderH + 20.0f;
            if (mouseX >= sliderX && mouseX <= sliderX + sliderW &&
                mouseY >= asteroidSliderY && mouseY <= asteroidSliderY + sliderH)
            {
                float t = (float)(mouseX - sliderX) / sliderW;
                t = clampf(t, 0.0f, 1.0f);
                gAsteroidSpeedFactor = asteroidMin + t * (asteroidMax - asteroidMin);
            }
        }

        // Запомняме текущото състояние на левия бутон за следващия кадър.
        gPrevMouseLeft = (mouseLeft == GLFW_PRESS);

        // ---------------------------------------------------------------------
        // 4) ПРОЕКЦИЯ И КАМЕРА (View / Projection матрици)
        // ---------------------------------------------------------------------

        float fov = glm::radians(45.0f); // поле на видимост
        glm::mat4 projection = glm::perspective(fov, gAspect, 0.1f, 100.0f);

        float baseDist = 8.0f;              // базово разстояние
        float radius   = baseDist * gZoom;  // реално разстояние според zoom

        float az = glm::radians(gCamAzimuthDeg);
        float el = glm::radians(gCamElevationDeg);

        // Позиция на камерата по сферични координати
        glm::vec3 camPos(
            radius * cosf(el) * cosf(az),
            radius * sinf(el),
            radius * cosf(el) * sinf(az)
        );

        // View матрица – гледаме към origin (където е Слънцето).
        glm::mat4 view = glm::lookAt(
            camPos,
            glm::vec3(0.0f),
            glm::vec3(0.0f, 1.0f, 0.0f)
        );

        // Настройваме параметри за осветлението в planetShader.
        planetShader.use();
        planetShader.setVec3("uViewPos", camPos);
        planetShader.setVec3("uLightPos", 0.0f, 0.0f, 0.0f);       // светлина от Слънцето
        planetShader.setVec3("uLightColor", 1.0f, 0.97f, 0.9f);    // топъл цвят
        planetShader.setFloat("uAmbientStrength", 0.25f);
        planetShader.setFloat("uSpecularStrength", 0.6f);
        planetShader.setFloat("uShininess", 32.0f);

        // ---------------------------------------------------------------------
        // 5) СЪЗДАВАНЕ НА АСТЕРОИД ПРИ НАТИСКАНЕ НА F
        // ---------------------------------------------------------------------

        int spawnState = glfwGetKey(window, GLFW_KEY_F);
        if (spawnState == GLFW_PRESS && !gSpawnKeyPrev)
        {
            // Реагираме само веднъж когато клавишът премине от RELEASE към PRESS.
            if (planets[gSelectedPlanetIndex].alive)
            {
                Asteroid a;
                a.position    = camPos;                         // стартираме от камерата
                a.targetIndex = gSelectedPlanetIndex;           // целта е текущо избраната планета
                a.speed       = 3.0f * gAsteroidSpeedFactor;    // скорост по слайдера
                a.scale       = 0.2f;                           // относителен размер
                a.active      = true;

                gAsteroids.push_back(a);
            }
        }
        gSpawnKeyPrev = (spawnState == GLFW_PRESS);

        // ---------------------------------------------------------------------
        // 6) ОБНОВЯВАНЕ НА АСТЕРОИДИТЕ
        // ---------------------------------------------------------------------

        for (auto& a : gAsteroids)
        {
            if (!a.active) continue;

            // Ако целевата планета още е жива – насочваме астероида към текущата й позиция.
            if (a.targetIndex >= 0 && planets[a.targetIndex].alive)
            {
                glm::vec3 targetPos = getPlanetPos(planets[a.targetIndex], currentTime);
                glm::vec3 dir = glm::normalize(targetPos - a.position);
                a.velocity = dir * a.speed;
            }

            // Преместваме астероида по посока velocity * dt.
            a.position += a.velocity * dt;

            // Ако излезе твърде далеч от сцената – деактивираме го.
            if (glm::length(a.position) > 50.0f) a.active = false;
        }

        // ---------------------------------------------------------------------
        // 7) КОЛИЗИИ: АСТЕРОИД ↔ ПЛАНЕТА
        // ---------------------------------------------------------------------

        for (auto& a : gAsteroids)
        {
            if (!a.active) continue;

            for (auto& p : planets)
            {
                if (!p.alive) continue; // планети, които вече са разрушени, се пропускат

                glm::vec3 planetPos = getPlanetPos(p, currentTime);

                // Приблизителни „сферични“ радиуси за проверка на сблъсък
                float planetRadius    = 0.5f * p.scale * 1.2f;
                float asteroidRadius  = 0.5f * a.scale;
                float sumR = planetRadius + asteroidRadius;

                glm::vec3 diff = a.position - planetPos;
                float dist2 = glm::dot(diff, diff);

                // Ако разстоянието между центровете е по-малко от сумата на радиусите -> удар.
                if (dist2 <= sumR * sumR)
                {
                    // Маркираме планетата като унищожена и спираме астероида.
                    p.alive = false;
                    a.active = false;
                    gDestroyedCount++;

                    // Пускаме ефектите при разрушаване: частици и shockwave.
                    spawnDisintegrationParticles(p, planetPos);
                    spawnShockwave(p, planetPos);
                    break;
                }
            }
        }

        // Обновяваме системата от частици и shockwave-ите (намаляваме life, увеличаваме радиус и т.н.)
        updateParticles(dt);
        updateShockwaves(dt);

        // ---------------------------------------------------------------------
        // 8) ИЗЧИСТВАНЕ НА ЕКРАНА
        // ---------------------------------------------------------------------
        glClearColor(0.0f, 0.0f, 0.02f, 1.0f);               // тъмно "космическо" синьо
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // ---------------------------------------------------------------------
        // 9) РЕНДЕР НА ФОНА (звездно небе)
        // ---------------------------------------------------------------------
        glDisable(GL_DEPTH_TEST);        // фонът винаги трябва да е най-отзад
        bgShader.use();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texBackground.id);
        glBindVertexArray(bgQuad.vao);
        glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
        glBindVertexArray(0);
        glEnable(GL_DEPTH_TEST);

        // ---------------------------------------------------------------------
        // 10) РЕНДЕР НА ОРБИТИТЕ
        // ---------------------------------------------------------------------
        orbitShader.use();
        orbitShader.setMat4("uMVP", projection * view);

        glBindVertexArray(orbit.vao);
        for (size_t i = 0; i < planets.size(); ++i)
        {
            const Planet& p = planets[i];
            float aAxis = p.orbitRadius;
            float e = clampf(p.orbitEccentricity, 0.0f, 0.95f);
            float bAxis = aAxis * std::sqrt(1.0f - e*e);

            // Подаваме параметрите на елипсата и наклона.
            orbitShader.setFloat("uRadiusX", aAxis);
            orbitShader.setFloat("uRadiusZ", bAxis);
            orbitShader.setFloat("uEccentricity", e);
            orbitShader.setFloat("uInclinationDeg", p.inclinationDeg);

            // Ако планетата е избрана – орбитата е по-светла (жълта).
            orbitShader.setVec3("uColor", (i == (size_t)gSelectedPlanetIndex && p.alive)
                                          ? glm::vec3(0.9f, 0.9f, 0.3f)
                                          : glm::vec3(0.4f, 0.4f, 0.4f));

            glDrawArrays(GL_LINE_LOOP, 0, orbit.vertexCount);
        }
        glBindVertexArray(0);

        // ---------------------------------------------------------------------
        // 11) РЕНДЕР НА SHOCKWAVE-И (разширяващи се пръстени)
        // ---------------------------------------------------------------------
        {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE); // additive blending – ефект „светене“
            glLineWidth(3.5f);

            orbitShader.use();
            glBindVertexArray(orbit.vao);

            for (const auto& s : gShockwaves)
            {
                if (!s.active) continue;

                float lifeNorm = clampf(s.life / s.maxLife, 0.0f, 1.0f);

                orbitShader.setFloat("uRadiusX", s.radius);
                orbitShader.setFloat("uRadiusZ", s.radius);
                orbitShader.setFloat("uEccentricity", 0.0f);
                orbitShader.setFloat("uInclinationDeg", s.inclinationDeg);

                glm::vec3 col = glm::vec3(1.0f, 0.9f, 0.4f) * lifeNorm;
                orbitShader.setVec3("uColor", col);

                // Преместваме пръстена в позицията на разрушената планета.
                glm::mat4 swMVP = projection * view * glm::translate(glm::mat4(1.0f), s.pos);
                orbitShader.setMat4("uMVP", swMVP);

                glDrawArrays(GL_LINE_LOOP, 0, orbit.vertexCount);
            }

            glBindVertexArray(0);

            // Връщаме uMVP обратно към стандартната (projection * view) за орбитите.
            orbitShader.setMat4("uMVP", projection * view);

            glLineWidth(1.0f);
            glDisable(GL_BLEND);
        }

        // ---------------------------------------------------------------------
        // 12) РЕНДЕР НА СЛЪНЦЕ + ПЛАНЕТИ + ЛУНА + АСТЕРОИДИ
        // ---------------------------------------------------------------------
        planetShader.use();
        glBindVertexArray(sphere.vao);
        glActiveTexture(GL_TEXTURE0);

        // --- Слънце ---
        {
            glm::mat4 model(1.0f);
            model = glm::rotate(model, currentTime * sunSelfRotationSpeed, glm::vec3(0,1,0));
            model = glm::scale(model, glm::vec3(sunScale));

            planetShader.setMat4("uModel", model);
            planetShader.setMat4("uMVP", projection * view * model);

            planetShader.setInt("uUseTexture", texSun.id ? 1 : 0);
            planetShader.setVec3("uColor", glm::vec3(1.0f, 0.9f, 0.3f));
            glBindTexture(GL_TEXTURE_2D, texSun.id);

            glDrawElements(GL_TRIANGLES, sphere.indexCount, GL_UNSIGNED_INT, 0);
        }

        // --- Планети ---
        for (size_t i = 0; i < planets.size(); ++i)
        {
            Planet& p = planets[i];
            if (!p.alive) continue; // унищожените не се рисуват

            float orbitAngle = getOrbitAngle(p, currentTime);
            glm::vec3 pos = getPlanetPos(p, currentTime);

            glm::mat4 model(1.0f);
            model = glm::translate(model, pos);
            model = glm::rotate(model, currentTime * p.selfRotationSpeed, glm::vec3(0,1,0));
            model = glm::scale(model, glm::vec3(p.scale));

            planetShader.setMat4("uModel", model);
            planetShader.setMat4("uMVP", projection * view * model);

            // Избираме дали има текстура за тази планета.
            bool useTex = (i < planetTextures.size() && planetTextures[i].id != 0);
            planetShader.setInt("uUseTexture", useTex ? 1 : 0);

            // Ако планетата е избрана – леко усилваме цвета.
            glm::vec3 drawColor = p.color * ((int)i == gSelectedPlanetIndex ? 1.2f : 1.0f);
            planetShader.setVec3("uColor", drawColor);

            glBindTexture(GL_TEXTURE_2D, useTex ? planetTextures[i].id : 0);
            glDrawElements(GL_TRIANGLES, sphere.indexCount, GL_UNSIGNED_INT, 0);

            // --- Луна (реализирана само за Земята чрез hasMoon) ---
            if (p.hasMoon)
            {
                float moonAngle = orbitAngle * p.moonOrbitMultiplier;

                glm::vec3 moonOffset(
                    p.moonOrbitRadius * std::cos(moonAngle),
                    0.0f,
                    p.moonOrbitRadius * std::sin(moonAngle)
                );

                float incRad = glm::radians(p.inclinationDeg);
                glm::mat4 tilt = glm::rotate(glm::mat4(1.0f), incRad, glm::vec3(1,0,0));
                moonOffset = glm::vec3(tilt * glm::vec4(moonOffset, 1.0f));

                glm::vec3 moonPos = pos + moonOffset;

                glm::mat4 moonModel(1.0f);
                moonModel = glm::translate(moonModel, moonPos);
                moonModel = glm::scale(moonModel, glm::vec3(p.moonScale));

                planetShader.setMat4("uModel", moonModel);
                planetShader.setMat4("uMVP", projection * view * moonModel);

                planetShader.setInt("uUseTexture", texAsteroid.id ? 1 : 0);
                planetShader.setVec3("uColor", glm::vec3(0.7f));
                glBindTexture(GL_TEXTURE_2D, texAsteroid.id);

                glDrawElements(GL_TRIANGLES, sphere.indexCount, GL_UNSIGNED_INT, 0);
            }
        }

        // --- Астероиди ---
        for (const Asteroid& a : gAsteroids)
        {
            if (!a.active) continue;

            glm::mat4 model(1.0f);
            model = glm::translate(model, a.position);
            model = glm::scale(model, glm::vec3(a.scale));

            planetShader.setMat4("uModel", model);
            planetShader.setMat4("uMVP", projection * view * model);

            planetShader.setInt("uUseTexture", texAsteroid.id ? 1 : 0);
            planetShader.setVec3("uColor", glm::vec3(0.8f, 0.8f, 0.2f));
            glBindTexture(GL_TEXTURE_2D, texAsteroid.id);

            glDrawElements(GL_TRIANGLES, sphere.indexCount, GL_UNSIGNED_INT, 0);
        }

        glBindVertexArray(0);

        // ---------------------------------------------------------------------
        // 13) РЕНДЕР НА ЧАСТИЦИТЕ (EXPLOSION/DEBRIS)
        // ---------------------------------------------------------------------
        {
            std::vector<float> gpu;
            gpu.reserve(gParticles.size() * 7); // pos(3) + color(3) + lifeNorm(1)

            for (const auto& pt : gParticles)
            {
                if (!pt.active) continue;
                float lifeNorm = clampf(pt.life / pt.maxLife, 0.0f, 1.0f);

                gpu.push_back(pt.pos.x);
                gpu.push_back(pt.pos.y);
                gpu.push_back(pt.pos.z);

                gpu.push_back(pt.color.r);
                gpu.push_back(pt.color.g);
                gpu.push_back(pt.color.b);

                gpu.push_back(lifeNorm);
            }

            if (!gpu.empty())
            {
                glDepthMask(GL_FALSE);                    // не записваме в depth буфера
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE);        // additive blending – светящи частици

                particleShader.use();
                particleShader.setMat4("uVP", projection * view);

                glBindVertexArray(particlesMesh.vao);
                glBindBuffer(GL_ARRAY_BUFFER, particlesMesh.vbo);
                glBufferData(GL_ARRAY_BUFFER, gpu.size() * sizeof(float), gpu.data(), GL_DYNAMIC_DRAW);

                glDrawArrays(GL_POINTS, 0, (GLsizei)(gpu.size() / 7));

                glBindVertexArray(0);

                glDisable(GL_BLEND);
                glDepthMask(GL_TRUE);
            }
        }

        // ---------------------------------------------------------------------
        // 14) РЕНДЕР НА UI ПАНЕЛ И БУТОНИ/СЛАЙДЕРИ (2D)
        // ---------------------------------------------------------------------
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        // Фонов правоъгълник за десния панел
        drawUIQuad(uiQuad, uiShader,
                   panelX, 0.0f, panelWidth, (float)height,
                   width, height,
                   0.05f, 0.05f, 0.08f, 1.0f);

        // Бутон за всяка планета
        for (size_t i = 0; i < planets.size(); ++i)
        {
            float by = buttonYStart + (float)i * (buttonHeight + buttonMargin);
            const Planet& p = planets[i];

            // Базов цвят на бутон
            float r = 0.2f, g = 0.2f, b = 0.3f;
            // Ако бутонът е за избраната планета – по-синкав
            if ((int)i == gSelectedPlanetIndex) { r = 0.3f; g = 0.4f; b = 0.6f; }
            // Ако планетата е разрушена – червеникав бутон
            if (!p.alive) { r = 0.2f; g = 0.05f; b = 0.05f; }

            drawUIQuad(uiQuad, uiShader,
                       buttonX, by, buttonW, buttonHeight,
                       width, height,
                       r, g, b, 1.0f);
        }

        // Слайдер за орбитална скорост – фон
        float orbitSliderY = slidersStartY;
        drawUIQuad(uiQuad, uiShader,
                   sliderX, orbitSliderY, sliderW, sliderH,
                   width, height,
                   0.15f, 0.15f, 0.2f, 1.0f);

        // Запълнена част на орбиталния слайдер
        float tOrbit = (gOrbitSpeedFactor - orbitMin) / (orbitMax - orbitMin);
        tOrbit = clampf(tOrbit, 0.0f, 1.0f);
        drawUIQuad(uiQuad, uiShader,
                   sliderX, orbitSliderY, sliderW * tOrbit, sliderH,
                   width, height,
                   0.3f, 0.7f, 0.3f, 1.0f);

        // Слайдер за скорост на астероидите – фон
        float asteroidSliderY = slidersStartY + sliderH + 20.0f;
        drawUIQuad(uiQuad, uiShader,
                   sliderX, asteroidSliderY, sliderW, sliderH,
                   width, height,
                   0.15f, 0.15f, 0.2f, 1.0f);

        // Запълнена част на астероидния слайдер
        float tAst = (gAsteroidSpeedFactor - asteroidMin) / (asteroidMax - asteroidMin);
        tAst = clampf(tAst, 0.0f, 1.0f);
        drawUIQuad(uiQuad, uiShader,
                   sliderX, asteroidSliderY, sliderW * tAst, sliderH,
                   width, height,
                   0.7f, 0.6f, 0.3f, 1.0f);

        glDisable(GL_BLEND);
        glEnable(GL_DEPTH_TEST);

        // ---------------------------------------------------------------------
        // 15) СМЯНА НА БУФЕРИТЕ И ОБРАБОТКА НА СЪБИТИЯ
        // ---------------------------------------------------------------------
        glfwSwapBuffers(window); // показваме новия кадър
        glfwPollEvents();        // обработваме input събитията
    }

    // -------------------------------------------------------------------------
    // ЧИСТЕНЕ НА РЕСУРСИ ПРИ ИЗХОД ОТ ПРОГРАМАТА
    // -------------------------------------------------------------------------

    glDeleteVertexArrays(1, &sphere.vao);
    glDeleteBuffers(1, &sphere.vbo);
    glDeleteBuffers(1, &sphere.ebo);

    glDeleteVertexArrays(1, &orbit.vao);
    glDeleteBuffers(1, &orbit.vbo);

    glDeleteVertexArrays(1, &uiQuad.vao);
    glDeleteBuffers(1, &uiQuad.vbo);

    glDeleteVertexArrays(1, &bgQuad.vao);
    glDeleteBuffers(1, &bgQuad.vbo);
    glDeleteBuffers(1, &bgQuad.ebo);

    glDeleteVertexArrays(1, &particlesMesh.vao);
    glDeleteBuffers(1, &particlesMesh.vbo);

    glfwTerminate(); // затваря прозореца и освобождава ресурсите на GLFW
    return 0;
}
