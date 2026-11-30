R"TILES(// Editable adaptation of Redux's Tiles showcase. Original source and assets are
// retained in the project. No replacement renderer, scene format or runtime.
class TilesScreen : Screen
{
    Font@ font;
    Font@ small;
    int cx = 10, cy = 10;
    float t = 0.0f;

    void onEnter()
    {
        @font = Assets::font("engine:freesans.sfn", uint(22));
        @small = Assets::font("engine:freesans.sfn", uint(18));
        Scene::load("asset:scene.json");
    }

    Vec2 placeOf(int x, int y)
    {
        return Vec2(20.0f + (float(x) + 0.5f) * 32.0f, 8.0f + (float(y) + 0.5f) * 32.0f);
    }

    void update(float dt)
    {
        t += dt;
        if (Input::repeated("left") && cx > 0) cx--;
        if (Input::repeated("right") && cx < 19) cx++;
        if (Input::repeated("up") && cy > 0) cy--;
        if (Input::repeated("down") && cy < 21) cy++;
        Vec2 at = placeOf(cx, cy);
        if (Input::held("accept")) Scene::setTile(at, uint(2));
        if (Input::held("alternate")) Scene::setTile(at, uint(3));
        if (Input::held("cancel")) Scene::setTile(at, uint(1));
    }

    void draw(Canvas@ c)
    {
        c.design(1280.0f, 720.0f);
        c.rect(0.0f, 0.0f, 1280.0f, 720.0f, Color(0.12f, 0.13f, 0.16f, 1.0f));
        Scene::draw(c);
        Vec2 at = placeOf(cx, cy);
        c.rectLine(at.x - 16.0f, at.y - 16.0f, 32.0f, 32.0f, 3.0f, Color(1.0f, 1.0f, 1.0f, 0.6f + 0.4f * sin(t * 6.0f)));
        c.text(small, Input::buttons("accept") + ": water   " + Input::buttons("alternate") + ": path   " + Input::buttons("cancel") + ": grass", 680.0f, 694.0f, Color(1.0f, 1.0f, 0.0f, 1.0f));
        c.text(small, "Drawn from a sheet: 16 frames for each", 24.0f, 694.0f, Color(0.85f, 0.9f, 1.0f, 1.0f));
    }
}
)TILES"
