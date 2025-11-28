#include <SFML/Graphics.hpp>
#include <vector>
#include <cmath>
#include <algorithm>
#include <limits>
#include <iostream>
#include <functional>
#include <thread>
#include <chrono>

struct Vertex {
    float x, y, z;
    Vertex(float x = 0, float y = 0, float z = 0) : x(x), y(y), z(z) {}
};

class TransformablePolygon {
private:
    std::vector<Vertex> originalVertices;
    std::vector<Vertex> transformedVertices;
    sf::Color color;
    Vertex center;
    float angle;
    bool isRotating;

public:
    TransformablePolygon(const std::vector<Vertex>& verts, const sf::Color& col)
        : originalVertices(verts), color(col), angle(0), isRotating(false) {
        transformedVertices = verts;
        calculateCenter();
    }

    void calculateCenter() {
        float x = 0, y = 0, z = 0;
        for (const auto& v : originalVertices) {
            x += v.x;
            y += v.y;
            z += v.z;
        }
        center = Vertex(x / originalVertices.size(),
            y / originalVertices.size(),
            z / originalVertices.size());
    }

    void rotate(float deltaAngle) {
        if (!isRotating) return;

        angle += deltaAngle;
        float rad = angle * 3.14159265f / 180.0f;
        float cosA = cos(rad);
        float sinA = sin(rad);

        transformedVertices.clear();
        for (const auto& v : originalVertices) {
            float x = v.x - center.x;
            float z = v.z - center.z;

            float newX = x * cosA - z * sinA;
            float newZ = x * sinA + z * cosA;

            transformedVertices.emplace_back(
                newX + center.x,
                v.y,
                newZ + center.z
            );
        }
    }

    void setRotation(bool rotating) { isRotating = rotating; }
    bool isRotatingNow() const { return isRotating; }

    const std::vector<Vertex>& getVertices() const { return transformedVertices; }
    const sf::Color& getColor() const { return color; }
    Vertex getCenter() const { return center; }
};

struct Polygon {
    std::vector<Vertex> vertices;
    sf::Color color;
    float a, b, c, d;

    Polygon(const std::vector<Vertex>& verts, const sf::Color& col) : vertices(verts), color(col) {
        calculatePlaneEquation();
    }

private:
    void calculatePlaneEquation() {
        if (vertices.size() < 3) return;

        Vertex v1 = vertices[0];
        Vertex v2 = vertices[1];
        Vertex v3 = vertices[2];
        // координаты вектора от v1 к v2
        float A1 = v2.x - v1.x;
        float B1 = v2.y - v1.y;
        float C1 = v2.z - v1.z;
        
        // координаты вектора от v1 к v3
        float A2 = v3.x - v1.x;
        float B2 = v3.y - v1.y;
        float C2 = v3.z - v1.z;
        
        // находим нормаль как векторное произведение получившихся векторов 
        a = B1 * C2 - B2 * C1;
        b = A2 * C1 - A1 * C2;
        c = A1 * B2 - A2 * B1;
        d = -(a * v1.x + b * v1.y + c * v1.z);
    }
};

struct Edge {
    float x;
    float dxdy;
    int dy;
    float z;
    float dzdx;
    float dzdy;

    Edge(float x, float dxdy, int dy, float z, float dzdx, float dzdy)
        : x(x), dxdy(dxdy), dy(dy), z(z), dzdx(dzdx), dzdy(dzdy) {}
};

class ScanlineZBuffer {
private:
    int width, height;
    std::vector<Polygon> polygons;
    std::vector<std::vector<int>> yGroup;

public:
    ScanlineZBuffer(int w, int h) : width(w), height(h) {
        yGroup.resize(height);
    }
    
    // добавление полигона
    void addPolygon(const Polygon& poly) {
        // добавляем многоугольник в вектор
        polygons.push_back(poly);
        // находим индекс добавленного многоугольника
        int polyIndex = polygons.size() - 1;
        // устанавливаем минимальное значение Y как значение y первой вершины 
        float minY = poly.vertices[0].y;
        // находим минимальное значение y
        for (const auto& vertex : poly.vertices) {
            if (vertex.y < minY) minY = vertex.y;
        }
        // находим строку c которой начинеться обработка полигона
        int topScanline = std::max(0, std::min(height - 1, static_cast<int>(std::floor(minY))));
        // добавляем индекс многоугольника в соответсвтуюший вектор
        yGroup[topScanline].push_back(polyIndex);
    }

    void clear() {
        polygons.clear();
        for (auto& group : yGroup) {
            group.clear();
        }
    }

    // Обычный рендеринг (все сразу)
    void render(sf::Image& image) {
        // обнуляем буфер экрана
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                image.setPixel(x, y, sf::Color::Black);
            }
        }
        // создаем вектора активных многоугольников и ребер
        std::vector<bool> activePolygons(polygons.size(), false);
        std::vector<std::vector<Edge>> activeEdges(polygons.size());
        // для каждой строки выполняем
        for (int y = 0; y < height; y++) {
            // минибуфер экрана
            std::vector<sf::Color> frameBuffer(width, sf::Color::Black);
            // z-буфер
            std::vector<float> zBuffer(width, -std::numeric_limits<float>::max());
            
            // обновляем вектор активных многоугольников
            for (int polyIndex : yGroup[y]) {
                activePolygons[polyIndex] = true;
                initializePolygonEdges(polyIndex, y, activeEdges[polyIndex]);
            }

            for (int polyIndex = 0; polyIndex < polygons.size(); polyIndex++) {
                if (!activePolygons[polyIndex]) continue;

                const Polygon& poly = polygons[polyIndex];
                std::vector<Edge>& edges = activeEdges[polyIndex];

                std::sort(edges.begin(), edges.end(),
                    [](const Edge& a, const Edge& b) { return a.x < b.x; });

                for (size_t i = 0; i < edges.size(); i += 2) {
                    if (i + 1 >= edges.size()) break;

                    Edge& leftEdge = edges[i];
                    Edge& rightEdge = edges[i + 1];

                    float z = leftEdge.z;
                    float dzdx = -poly.a / poly.c;

                    int startX = std::max(0, static_cast<int>(std::ceil(leftEdge.x)));
                    int endX = std::min(width - 1, static_cast<int>(std::floor(rightEdge.x)));

                    for (int x = startX; x <= endX; x++) {
                        float pixelZ = z;

                        if (pixelZ > zBuffer[x]) {
                            zBuffer[x] = pixelZ;
                            frameBuffer[x] = poly.color;
                        }

                        z += dzdx;
                    }
                }
            }

            for (int x = 0; x < width; x++) {
                image.setPixel(x, y, frameBuffer[x]);
            }
            // для всех активных многоугольников обновляем данные их ребер
            for (int polyIndex = 0; polyIndex < polygons.size(); polyIndex++) {
                if (!activePolygons[polyIndex]) continue;

                std::vector<Edge>& edges = activeEdges[polyIndex];
                std::vector<Edge> newEdges;

                // обновляем данные всех ребер а именно координату z и длину y
                for (Edge& edge : edges) {
                    edge.dy--;
                    if (edge.dy > 0) {
                        edge.x += edge.dxdy;
                        edge.z += edge.dzdx * edge.dxdy + edge.dzdy;
                        newEdges.push_back(edge);
                    }
                }

                edges = newEdges;

                if (edges.empty()) {
                    activePolygons[polyIndex] = false;
                }
            }
        }
    }

    // Демонстрационный рендеринг с показом Z-буфера
    void renderWithZBufferDemo(sf::RenderWindow& demoWindow, sf::Image& finalImage, float delayBetweenPolygons = 0.001f) {
        // Очищаем финальное изображение
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                finalImage.setPixel(x, y, sf::Color::Black);
            }
        }

        // Создаем вектора для хранения активных многоегольников
        std::vector<bool> activePolygons(polygons.size(), false);
        // и вектор для активных ребер
        std::vector<std::vector<Edge>> activeEdges(polygons.size());

        // Z-буфер для демонстрации (черно-белое изображение глубины)
        sf::Image zBufferImage;
        zBufferImage.create(width, height, sf::Color::Black);

        for (int y = 0; y < height; y++) {
            std::vector<sf::Color> frameBuffer(width, sf::Color::Black);
            std::vector<float> zBuffer(width, -std::numeric_limits<float>::max());

            for (int polyIndex : yGroup[y]) {
                activePolygons[polyIndex] = true;
                initializePolygonEdges(polyIndex, y, activeEdges[polyIndex]);
            }

            for (int polyIndex = 0; polyIndex < polygons.size(); polyIndex++) {
                if (!activePolygons[polyIndex]) continue;

                const Polygon& poly = polygons[polyIndex];
                std::vector<Edge>& edges = activeEdges[polyIndex];

                std::sort(edges.begin(), edges.end(),
                    [](const Edge& a, const Edge& b) { return a.x < b.x; });

                for (size_t i = 0; i < edges.size(); i += 2) {
                    if (i + 1 >= edges.size()) break;

                    Edge& leftEdge = edges[i];
                    Edge& rightEdge = edges[i + 1];

                    float z = leftEdge.z;
                    float dzdx = -poly.a / poly.c;

                    int startX = std::max(0, static_cast<int>(std::ceil(leftEdge.x)));
                    int endX = std::min(width - 1, static_cast<int>(std::floor(rightEdge.x)));

                    for (int x = startX; x <= endX; x++) {
                        float pixelZ = z;

                        if (pixelZ > zBuffer[x]) {
                            zBuffer[x] = pixelZ;
                            frameBuffer[x] = poly.color;

                            // Обновляем Z-буфер изображение (черно-белое)
                            // Нормализуем глубину к диапазону 0-255
                            float normalizedZ = (pixelZ + 100) / 200.0f * 255.0f;
                            normalizedZ = std::max(0.0f, std::min(255.0f, normalizedZ));
                            zBufferImage.setPixel(x, y, sf::Color(normalizedZ, normalizedZ, normalizedZ));
                        }

                        z += dzdx;
                    }
                }

                // Обновляем демонстрационное окно после обработки каждого многоугольника
                sf::Texture zBufferTexture;
                zBufferTexture.loadFromImage(zBufferImage);
                sf::Sprite zBufferSprite(zBufferTexture);

                demoWindow.clear();
                demoWindow.draw(zBufferSprite);
                demoWindow.display();

                // Задержка для демонстрации
                std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<int>(delayBetweenPolygons * 1000)));
            }

            // Копируем обработанную строку в финальное изображение
            for (int x = 0; x < width; x++) {
                finalImage.setPixel(x, y, frameBuffer[x]);
            }

            for (int polyIndex = 0; polyIndex < polygons.size(); polyIndex++) {
                if (!activePolygons[polyIndex]) continue;

                std::vector<Edge>& edges = activeEdges[polyIndex];
                std::vector<Edge> newEdges;

                for (Edge& edge : edges) {
                    edge.dy--;
                    if (edge.dy > 0) {
                        edge.x += edge.dxdy;
                        edge.z += edge.dzdx * edge.dxdy + edge.dzdy;
                        newEdges.push_back(edge);
                    }
                }

                edges = newEdges;

                if (edges.empty()) {
                    activePolygons[polyIndex] = false;
                }
            }
        }
    }

private:
    void initializePolygonEdges(int polyIndex, int currentY, std::vector<Edge>& edges) {
        const Polygon& poly = polygons[polyIndex];
        edges.clear();
        // находим количество вершин многоугольника
        size_t n = poly.vertices.size();
        for (size_t i = 0; i < n; i++) {
            
            // берем две вершины многоугольника
            const Vertex& v1 = poly.vertices[i];
            const Vertex& v2 = poly.vertices[(i + 1) % n];
            // если разница между координатыми y вершин слишком мала, то пропускаем это ребро как параллельное OX
            if (std::abs(v1.y - v2.y) < 1e-6) continue;

            // находим какая вершина находиться выше, какая ниже по координате y
            // причем не забываем, что чем выше координата тем она должна быть меньше потому что ось OY направлена вниз
            const Vertex& top = (v1.y < v2.y) ? v1 : v2;
            const Vertex& bottom = (v1.y < v2.y) ? v2 : v1;

            // если текущая строка находиться между вершинами ребра
            if (currentY >= top.y && currentY <= bottom.y) {
                // длина ребра равна разнице между его координатами
                float dy = bottom.y - top.y;
                
                //изменение координаты x от изменения координаты y 
                float dxdy = (bottom.x - top.x) / dy;
                // изменение координаты z от изменения координаты y
                float dzdy = (bottom.z - top.z) / dy;// иными словами частые производные
                // начальное значение x 
                float startX = top.x + dxdy * (currentY - top.y);
                // начальное значение z
                float startZ = top.z + dzdy * (currentY - top.y);

                // 
                float dzdx = -poly.a / poly.c;
                float dzdy_plane = -poly.b / poly.c;

                edges.emplace_back(startX, dxdy, static_cast<int>(dy),
                    startZ, dzdx, dzdy_plane);
            }
        }

        if (edges.size() % 2 != 0) {
            std::cout << "Warning: Odd number of edges for polygon " << polyIndex << std::endl;
        }
    }
};

class Button {
private:
    sf::RectangleShape shape;
    sf::Text text;
    bool isActive;

public:
    Button(float x, float y, float width, float height,
        const std::string& btnText, sf::Font& font)
        : isActive(false) {
        shape.setPosition(x, y);
        shape.setSize(sf::Vector2f(width, height));
        shape.setFillColor(sf::Color(0, 255, 0));
        shape.setOutlineColor(sf::Color::White);
        shape.setOutlineThickness(2);

        text.setString(btnText);
        text.setFont(font);
        text.setCharacterSize(20);
        text.setFillColor(sf::Color::White);

        updateTextPosition();
    }

    bool contains(float x, float y) const {
        return shape.getGlobalBounds().contains(x, y);
    }

    void setActive(bool active) {
        isActive = active;
        shape.setFillColor(isActive ? sf::Color(255, 0, 0) : sf::Color(0, 255, 0));
    }

    void setText(const std::string& newText) {
        text.setString(newText);
        updateTextPosition();
    }

    bool isOn() const {
        return isActive;
    }

    void draw(sf::RenderWindow& window) const {
        window.draw(shape);
        window.draw(text);
    }

private:
    void updateTextPosition() {
        sf::FloatRect textBounds = text.getLocalBounds();
        sf::FloatRect shapeBounds = shape.getGlobalBounds();
        text.setPosition(shapeBounds.left + (shapeBounds.width - textBounds.width) / 2,
            shapeBounds.top + (shapeBounds.height - textBounds.height) / 2);
    }
};

int main() {
    const int WIDTH = 800;
    const int HEIGHT = 600;

    sf::RenderWindow window(sf::VideoMode(WIDTH, HEIGHT), "3D Z-Buffer Algorithm");
    sf::Image image;
    image.create(WIDTH, HEIGHT, sf::Color::Black);

    // Загрузка шрифта
    sf::Font font;
    if (!font.loadFromFile("arial.ttf")) {
        std::cout << "Failed to load font, using default" << std::endl;
    }

    // Создание кнопок
    Button rotationButton(50, 50, 200, 30, "Rotation: Start", font);
    Button demoButton(50, 90, 200, 30, "Show Z-Buffer Demo", font);

    // Создание трансформируемых фигур
    TransformablePolygon rectangle({
        Vertex(300, 200, 60),
        Vertex(300, 400, 40),
        Vertex(500, 400, 40),
        Vertex(500, 200, 60)
        }, sf::Color::Blue);

    TransformablePolygon rectangle1({
        Vertex(400, 200, -20),
        Vertex(400, 400, -40),
        Vertex(600, 400, -40),
        Vertex(600, 200, -20)
        }, sf::Color::Yellow);

    TransformablePolygon triangle({
        Vertex(350, 250, 10),
        Vertex(450, 250, 10),
        Vertex(400, 350, 110)
        }, sf::Color::Red);

    TransformablePolygon quad({
        Vertex(250, 150, 40),
        Vertex(250, 300, 80),
        Vertex(400, 300, 80),
        Vertex(400, 150, 40)
        }, sf::Color::Green);

    TransformablePolygon triangle2({
        Vertex(450, 450, 30),
        Vertex(550, 450, 30),
        Vertex(500, 550, 80)
        }, sf::Color::Yellow);

    TransformablePolygon quad2({
        Vertex(250, 350, 10),
        Vertex(250, 500, 80),
        Vertex(400, 500, 80),
        Vertex(400, 350, 10)
        }, sf::Color::Magenta);

    std::vector<std::reference_wrapper<TransformablePolygon>> shapes = {
        rectangle1, triangle, quad, triangle2, quad2,rectangle
    };

    ScanlineZBuffer scanner(WIDTH, HEIGHT);
    sf::Clock clock;

    bool needsRerender = true;
    bool isInDemoMode = false;

    while (window.isOpen()) {
        sf::Event event;
        while (window.pollEvent(event)) {
            if (event.type == sf::Event::Closed)
                window.close();

            if (event.type == sf::Event::MouseButtonPressed) {
                if (event.mouseButton.button == sf::Mouse::Left) {
                    float mouseX = event.mouseButton.x;
                    float mouseY = event.mouseButton.y;

                    if (rotationButton.contains(mouseX, mouseY) && !isInDemoMode) {
                        bool newState = !rotationButton.isOn();
                        rotationButton.setActive(newState);
                        rotationButton.setText(newState ? "Rotation: Stop" : "Rotation: Start");

                        for (auto& shape : shapes) {
                            shape.get().setRotation(newState);
                        }
                        needsRerender = true;
                    }
                    else if (demoButton.contains(mouseX, mouseY) && !isInDemoMode) {
                        // Включаем демонстрационный режим
                        isInDemoMode = true;

                        // Останавливаем вращение
                        if (rotationButton.isOn()) {
                            rotationButton.setActive(false);
                            rotationButton.setText("Rotation: Start");
                            for (auto& shape : shapes) {
                                shape.get().setRotation(false);
                            }
                        }

                        // Создаем демонстрационное окно
                        sf::RenderWindow demoWindow(sf::VideoMode(WIDTH, HEIGHT), "Z-Buffer Demo - Depth Visualization");

                        // Обновляем сканер с текущими полигонами
                        scanner.clear();
                        for (auto& shape : shapes) {
                            scanner.addPolygon(Polygon(shape.get().getVertices(), shape.get().getColor()));
                        }

                        // Запускаем демонстрационный рендеринг
                        scanner.renderWithZBufferDemo(demoWindow, image, 0.5f); //секунды задержки между многоугольниками

                        // Закрываем демонстрационное окно
                        demoWindow.close();

                        // Возвращаемся в обычный режим
                        isInDemoMode = false;
                        needsRerender = true;
                    }
                }
            }
        }

        // Обновление сканера с текущими полигонами
        if (needsRerender && !isInDemoMode) {
            scanner.clear();
            for (auto& shape : shapes) {
                scanner.addPolygon(Polygon(shape.get().getVertices(), shape.get().getColor()));
            }
            needsRerender = false;
        }

        // Вращение фигур (только в обычном режиме)
        if (rotationButton.isOn() && !isInDemoMode) {
            float deltaTime = clock.restart().asSeconds();
            for (auto& shape : shapes) {
                shape.get().rotate(45.0f * deltaTime);
            }
            needsRerender = true;
        }
        else {
            clock.restart();
        }

        // Рендеринг (только в обычном режиме)
        if (!isInDemoMode) {
            scanner.render(image);
        }

        // Создание текстуры и спрайта
        sf::Texture texture;
        texture.loadFromImage(image);
        sf::Sprite sprite(texture);

        window.clear();

        // Показываем основное изображение только если не в демо-режиме
        if (!isInDemoMode) {
            window.draw(sprite);
        }
        else {
            // В демо-режиме можно показать черный экран или сообщение
            sf::Text demoText;
            demoText.setFont(font);
            demoText.setString("Z-Buffer Demo in progress...");
            demoText.setCharacterSize(24);
            demoText.setFillColor(sf::Color::White);
            demoText.setPosition(WIDTH / 2 - 150, HEIGHT / 2);
            window.draw(demoText);
        }

        // Отрисовка кнопок
        rotationButton.draw(window);
        demoButton.draw(window);

        window.display();
    }

    return 0;
}