R"DIGGER(// Editable, smaller adaptation of upstream Cook Digger. Native graph source, no custom runtime.
// Original template remains in tools/cook/templates/digger. Beetles, rolling and timer are not in this adaptation.
class Digger : Screen
{
    Font@ font;
    array<int> original = {2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 0, 1, 1, 3, 1, 1, 4, 1, 2, 2, 1, 2, 2, 1, 1, 3, 1, 1, 2, 2, 1, 1, 4, 1, 1, 3, 1, 1, 2, 2, 1, 1, 3, 1, 1, 2, 4, 1, 2, 2, 1, 1, 1, 1, 4, 1, 1, 1, 2, 2, 1, 1, 1, 1, 1, 1, 1, 5, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2};
    array<int> mine(80);
    array<bool> falling(80);
    int px = 1, py = 1, gems = 0;
    int need = 4;
    bool won = false, lost = false;
    float tick = 0.0f;

    void reset()
    {
        for (int i = 0; i < 80; i++)
        {
            mine[i] = original[i];
            falling[i] = false;
        }
        px = 1;
        py = 1;
        gems = 0;
        won = false;
        lost = false;
        tick = 0.0f;
    }

    void onEnter()
    {
        @font = Assets::font("engine:freesans.sfn", uint(24));
        reset();
    }

    void tryMove(int dx, int dy)
    {
        int nx = px + dx, ny = py + dy;
        int at = ny * 10 + nx;
        int cell = mine[at];
        if (cell == 2) return;
        if (cell == 5 && gems < need) return;
        if (cell == 3)
        {
            if (dy != 0) return;
            int beyond = at + dx;
            if (mine[beyond] != 0 || falling[at]) return;
            mine[beyond] = 3;
            falling[beyond] = false;
        }
        if (cell == 4) gems++;
        if (cell == 5) won = true;
        mine[at] = 0;
        px = nx;
        py = ny;
    }

    void settle()
    {
        for (int j = 0; j < 60; j++)
        {
            int i = 69 - j;
            int cell = mine[i];
            if (cell == 3 || cell == 4)
            {
                int below = i + 10;
                if (below == py * 10 + px)
                {
                    if (falling[i]) lost = true;
                    falling[i] = false;
                }
                else
                {
                    if (mine[below] == 0)
                    {
                        mine[below] = cell;
                        falling[below] = true;
                        mine[i] = 0;
                    }
                    falling[i] = false;
                }
            }
        }
    }

    void update(float dt)
    {
        if (won || lost)
        {
            if (Input::pressed("accept")) reset();
        }
        else
        {
            if (Input::repeated("left")) tryMove(-1, 0);
            else if (Input::repeated("right")) tryMove(1, 0);
            else if (Input::repeated("up")) tryMove(0, -1);
            else if (Input::repeated("down")) tryMove(0, 1);
            tick += dt;
            if (tick >= 0.12f)
            {
                tick = 0.0f;
                settle();
            }
        }
    }

    void draw(Canvas@ c)
    {
        c.design(1280.0f, 720.0f);
        c.rect(0.0f, 0.0f, 1280.0f, 720.0f, Color(0.06f, 0.05f, 0.08f, 1.0f));
        for (int row = 0; row < 8; row++)
        {
            for (int col = 0; col < 10; col++)
            {
                int cell = mine[row * 10 + col];
                float sx = 280.0f + float(col) * 64.0f;
                float sy = 100.0f + float(row) * 64.0f;
                c.rect(sx, sy, 62.0f, 62.0f, Color(0.18f, 0.11f, 0.08f, 1.0f));
                if (cell == 1) c.rect(sx, sy, 62.0f, 62.0f, Color(0.42f, 0.27f, 0.16f, 1.0f));
                if (cell == 2) c.rect(sx, sy, 62.0f, 62.0f, Color(0.32f, 0.35f, 0.44f, 1.0f));
                if (cell == 3) c.circle(sx + 31.0f, sy + 31.0f, 28.0f, Color(0.55f, 0.52f, 0.50f, 1.0f));
                if (cell == 4) c.circle(sx + 31.0f, sy + 31.0f, 17.0f, Color(0.35f, 0.85f, 1.0f, 1.0f));
                if (cell == 5)
                {
                    if (gems >= need) c.rect(sx + 6.0f, sy + 6.0f, 50.0f, 50.0f, Green);
                    else c.rect(sx + 6.0f, sy + 6.0f, 50.0f, 50.0f, Gray);
                }
            }
        }
        if (!lost) c.rect(290.0f + float(px) * 64.0f, 110.0f + float(py) * 64.0f, 42.0f, 42.0f, Yellow);
        c.text(font, "DIGGER | Collect four gems and reach the exit", 280.0f, 48.0f, White);
        c.rect(280.0f, 640.0f, 256.0f, 16.0f, Gray);
        c.rect(280.0f, 640.0f, float(gems) * 64.0f, 16.0f, Green);
        if (won) c.text(font, "Escaped! Accept to restart.", 600.0f, 640.0f, Green);
        if (lost) c.text(font, "Crushed! Accept to restart.", 600.0f, 640.0f, Red);
    }
}
)DIGGER"
