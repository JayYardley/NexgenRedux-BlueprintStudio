#include "ui/screen_rules.h"
#include <stdlib.h>
#include <cstdio>
#include "ui/ui.h"
#include "ui/design_geometry.h"

#include <math.h>
#include <string.h>

namespace nx
{
    namespace
    {
        float mix(float a, float b, float t) { return a + (b - a) * t; }
        Color mix(const Color& a, const Color& b, float t) { return { mix(a.r, b.r, t), mix(a.g, b.g, t), mix(a.b, b.b, t), mix(a.a, b.a, t) }; }
        Color times(const Color& a, const Color& b) { return { a.r * b.r, a.g * b.g, a.b * b.b, a.a * b.a }; }
        Color faded(const Color& c, float a) { return { c.r, c.g, c.b, c.a * a }; }

        // In the order of the bits that theme.cpp gives them.
        void put(UiLook& out, const UiLook& from, u16 given)
        {
            if (given & 1) out.back = from.back;
            if (given & 2) out.text = from.text;
            if (given & 4) out.line = from.line;
            if (given & 8) out.track = from.track;
            if (given & 16) out.lineWidth = from.lineWidth;
            if (given & 32) out.radius = from.radius;
            if (given & 64) out.scale = from.scale;
            if (given & 128) out.shadow = from.shadow;
        }
    }

    void Ui::animate(Widget& w, float dt,const Widget* preview,int state,float timelineTime)
    {
        if (!w.paints())
        {
            return;
        }
        if(w.animationDuration>0)
        {
            if(timelineTime>=0)w.animationTime=fminf(timelineTime,w.animationDuration);
            else if(w.animationDirection&&dt>0)
            {
                const float t=w.animationTime+dt*static_cast<float>(w.animationDirection);
                if(w.animationLoop)
                {
                    float wrapped=fmodf(t,w.animationDuration);
                    w.animationTime=wrapped<0?wrapped+w.animationDuration:wrapped;
                }
                else
                {
                    w.animationTime=fminf(fmaxf(t,0),w.animationDuration);
                    if((w.animationDirection>0&&t>=w.animationDuration)||(w.animationDirection<0&&t<=0))w.animationDirection=0;
                }
            }
            for(unsigned i=0;i<5;++i)
            {
                const auto& keys=w.animationKeys[i];if(keys.empty())continue;
                float value=keys.front().value;
                for(size_t j=1;j<keys.size();++j)
                {
                    const auto& a=keys[j-1];const auto& b=keys[j];
                    if(w.animationTime<b.time){value=mix(a.value,b.value,fmaxf(0,(w.animationTime-a.time)/(b.time-a.time)));break;}
                    value=b.value;
                }
                w.animationValues[i]=value;
            }
        }
        if (w.style)
        {
            const UiStyle& s = *w.style;
            const bool on[] = { true, m_hovered == &w, w.checked || (w.kind == WidgetKind::Button && w.parent && w.parent->parent && w.parent->parent->kind == WidgetKind::Tabs && w.parent->parent->chosen == w.tag),
                m_focus == &w || m_editing == &w, w.pressed > 0 || (m_held == &w && m_hovered == &w), !w.enabled };
            UiLook wanted = s.looks[0];
            for (u32 i = 1; i < static_cast<u32>(UiState::Count); i++)
            {
                if (&w==preview&&state>=0?i==static_cast<u32>(state):on[i])
                {
                    put(wanted, s.looks[i], s.given[i]);
                }
            }
            const float k = (&w==preview&&state>=0)||!w.lookReady || s.seconds <= 0 ? 1 : 1 - powf(0.05f, dt / s.seconds);
            UiLook& l = w.look;
            l.back = mix(l.back, wanted.back, k);
            l.text = mix(l.text, wanted.text, k);
            l.line = mix(l.line, wanted.line, k);
            l.track = mix(l.track, wanted.track, k);
            l.lineWidth = mix(l.lineWidth, wanted.lineWidth, k);
            l.radius = mix(l.radius, wanted.radius, k);
            l.scale = mix(l.scale, wanted.scale, k);
            l.shadow = mix(l.shadow, wanted.shadow, k);
            const float range = w.high - w.low;
            const float part = w.kind == WidgetKind::Toggle ? (w.checked ? 1.0f : 0.0f) : range != 0 ? (w.value - w.low) / range : 0;
            w.amount = mix(w.amount, part, !w.lookReady || m_held == &w ? 1 : 1 - powf(0.02f, dt / 0.15f));
            if (w.meter)
            {
                UiMeter& m = *w.meter;
                m.ghost = !w.lookReady || m.ghost < w.amount ? w.amount : mix(m.ghost, w.amount, 1 - powf(0.02f, dt / 1.2f));
            }
            w.lookReady = true;
        }
        w.pressed = w.pressed > dt ? w.pressed - dt : 0;
        w.scroll = fabsf(w.scrollTo - w.scroll) < 0.3f ? w.scrollTo : mix(w.scroll, w.scrollTo, m_dragged == &w ? 1 : 1 - powf(0.001f, dt / 0.35f));
        for (Widget* child : w.children)
        {
            animate(*child, dt,preview,state,timelineTime);
        }
    }

    void Ui::drawBox(Canvas& c, const UiLook& look, const UiStyle& style, float x, float y, float w, float h)
    {
        if (look.shadow > 0)
        {
            c.roundRect(x - 2, y + 5, w + 4, h + 3, look.radius + 3, { 0, 0, 0, look.shadow * 0.5f });
            c.roundRect(x + 1, y + 2, w - 2, h + 3, look.radius + 1, { 0, 0, 0, look.shadow * 0.5f });
        }
        if (style.image && style.image->ready)
        {
            c.nineSlice(*style.image, x, y, w, h, style.slice, look.back);
        }
        else if (look.back.a > 0.003f)
        {
            if (look.radius > 0.5f)
            {
                c.roundRect(x, y, w, h, look.radius, look.back);
            }
            else
            {
                c.rect(x, y, w, h, look.back);
            }
        }
        if (look.lineWidth > 0.2f && look.line.a > 0.003f)
        {
            c.roundLine(x, y, w, h, look.radius, look.lineWidth, look.line);
        }
    }

    void Ui::drawText(Canvas& c, const Widget& w, const char* text, float x, float y, float width, float height, const Color& color, Align align)
    {
        const Asset* face = fontOf(w);
        if (face == nullptr || *text == 0)
        {
            return;
        }
        const Asset& font = *face;
        u32 lines = 1;
        for (const char* p = text; *p; p++)
        {
            lines += *p == '\n';
        }
        // The font's line is taller below the letters than above them.
        const float tall = lineHeight(w) * static_cast<float>(lines);
        const float top = w.wrap ? y : y + (height - tall) * 0.5f;
        const float at = align == Align::Center ? x + width * 0.5f : align == Align::Right ? x + width : x;
        const auto pass = [&](float dx, float dy, const Color& ink)
        {
            if (w.wrap) c.paragraph(font, text, x + dx, y + dy, width, ink, align);
            else c.text(font, text, at + dx, top + dy, ink, align);
        };
        if (const UiTextLook* t = w.textLook)
        {
            // Behind the letters: the shadow, then the outline, both fading with the text.
            const float wide = t->outlineWidth;
            if (t->shadow.a > 0.003f)
            {
                pass(t->shadowX, t->shadowY, { t->shadow.r, t->shadow.g, t->shadow.b, t->shadow.a * color.a });
            }
            if (wide > 0 && t->outline.a > 0.003f)
            {
                const Color ink{ t->outline.r, t->outline.g, t->outline.b, t->outline.a * color.a };
                const float d = wide * 0.7071f;
                const float around[8][2] = { { wide, 0 }, { -wide, 0 }, { 0, wide }, { 0, -wide }, { d, d }, { -d, d }, { d, -d }, { -d, -d } };
                for (const auto& way : around) pass(way[0], way[1], ink);
            }
            if (t->underline && !w.wrap && lines == 1 && font.font)
            {
                const float length = m_canvas.measure(font, text).x;
                const float left = align == Align::Center ? at - length * 0.5f : align == Align::Right ? at - length : at;
                const float below = top + (font.font->ascent + 2) * font.font->scale;
                c.rect(left, below, length, (lineHeight(w) > 16 ? lineHeight(w) * 0.06f : 1.0f), color);
            }
        }
        pass(0, 0, color);
    }

    void Ui::drawField(Canvas& c, Widget& w, float x, float y)
    {
        const float left = w.pad(0), inner = w.w - left - w.pad(2);
        const bool editing = m_editing == &w;
        std::string text = w.text;
        u32 caret = w.caret < text.size() ? w.caret : static_cast<u32>(text.size());
        if (w.secret)
        {
            u32 letters = 0, before = 0;
            for (u32 i = 0; i < text.size(); i++)
            {
                const bool first = (static_cast<u8>(text[i]) & 0xC0) != 0x80;
                letters += first;
                before += first && i < caret;
            }
            text.assign(letters, '*');
            caret = before;
        }
        const float at = textWidth(w, text.substr(0, caret).c_str());
        if (editing)
        {
            w.textShift = at - w.textShift > inner - 4 ? at - inner + 4 : at < w.textShift ? at : w.textShift;
        }
        else
        {
            w.textShift = 0;
        }
        c.push();
        c.clip(x + left - 2, y, inner + 4, w.h);
        if (text.empty() && !w.hint.empty())
        {
            const char* hint = w.hint[0] == '@' ? word(w.hint.c_str() + 1) : w.hint.c_str();
            drawText(c, w, hint, x + left, y, inner, w.h, faded(w.look.text, 0.6f), Align::Left);
        }
        drawText(c, w, text.c_str(), x + left - w.textShift, y, inner, w.h, w.look.text, Align::Left);
        if (editing && fmodf(m_time, 1.0f) < 0.55f)
        {
            const float tall = lineHeight(w) * 0.95f;
            c.rect(x + left + at - w.textShift, y + (w.h - tall) * 0.5f, 2, tall, w.look.text);
        }
        c.pop();
    }

    void Ui::drawScrollBar(Canvas& c, const Widget& w, float x, float y)
    {
        if (w.contentH <= w.h + 1)
        {
            return;
        }
        const UiStyle* bar = m_theme.find("bar");
        const float length = w.h * w.h / w.contentH;
        const float tall = length < 28 ? 28 : length;
        const float at = w.scroll / (w.contentH - w.h) * (w.h - tall);
        c.roundRect(x + w.w + 5, y, 5, w.h, 2.5f, bar->looks[0].track);
        c.roundRect(x + w.w + 5, y + at, 5, tall, 2.5f, bar->looks[0].line);
    }

    void Ui::drawMeter(Canvas& c, const Widget& w, float x, float y, float width, float height, float alpha)
    {
        const UiMeter& m = *w.meter;
        if (width <= 0 || height <= 0)
        {
            return;
        }
        const float part = w.amount < 0 ? 0 : w.amount > 1 ? 1 : w.amount;
        const auto picture = [&](const Asset* a, const Color& tint, float ox)
        {
            if (a && a->ready)
            {
                c.image(*a, x + ox, y, width, height, tint);
            }
        };
        // The share of a picture that stands for so much of the whole, in that tint.
        const auto share = [&](const Asset* a, float amount, const Color& tint)
        {
            if (amount <= 0)
            {
                return;
            }
            const Asset* texture = a && a->ready ? a : nullptr;
            if (m.mode == UiMeter::Fill::Radial || m.mode == UiMeter::Fill::RadialBack)
            {
                // A fan from the middle out to the edge, from twelve o'clock.
                constexpr u32 kSteps = 48;
                Vec2 points[kSteps + 2], uvs[kSteps + 2];
                u32 indices[kSteps * 3];
                const float turn = m.mode == UiMeter::Fill::RadialBack ? -6.2831853f : 6.2831853f;
                points[0] = Vec2(x + width * 0.5f, y + height * 0.5f);
                uvs[0] = Vec2(0.5f, 0.5f);
                for (u32 i = 0; i <= kSteps; ++i)
                {
                    const float at = turn * amount * static_cast<float>(i) / kSteps;
                    const float sx = sinf(at), sy = -cosf(at);
                    const float reach = 0.5f / (fabsf(sx) > fabsf(sy) ? fabsf(sx) : fabsf(sy));
                    uvs[i + 1] = Vec2(0.5f + sx * reach, 0.5f + sy * reach);
                    points[i + 1] = Vec2(x + uvs[i + 1].x * width, y + uvs[i + 1].y * height);
                }
                for (u32 i = 0; i < kSteps; ++i)
                {
                    indices[i * 3] = 0;
                    indices[i * 3 + 1] = i + 1;
                    indices[i * 3 + 2] = i + 2;
                }
                c.mesh(texture, points, uvs, nullptr, kSteps + 2, indices, kSteps * 3, tint);
                return;
            }
            float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
            switch (m.mode)
            {
            case UiMeter::Fill::Left: u0 = 1 - amount; break;
            case UiMeter::Fill::Up: v0 = 1 - amount; break;
            case UiMeter::Fill::Down: v1 = amount; break;
            case UiMeter::Fill::Center: u0 = (1 - amount) * 0.5f; u1 = 1 - u0; break;
            default: u1 = amount; break;
            }
            const Vec2 uvs[4] = { { u0, v0 }, { u1, v0 }, { u1, v1 }, { u0, v1 } };
            Vec2 points[4];
            for (u32 i = 0; i < 4; ++i)
            {
                points[i] = Vec2(x + uvs[i].x * width, y + uvs[i].y * height);
            }
            const u32 indices[6] = { 0, 1, 2, 0, 2, 3 };
            c.mesh(texture, points, uvs, nullptr, 4, indices, 6, tint);
        };
        const Color fade{ 1, 1, 1, alpha };
        picture(m.back, fade, 0);
        // Marks where a shape is solid, whatever the widget has faded to.
        const auto stencil = [&](const auto& shape)
        {
            const float faded = c.alpha();
            c.setAlpha(1);
            c.mask();
            shape();
            c.masked(true);
            c.setAlpha(faded);
        };
        // Nothing inside shows past the mask picture, or past the back when there is none.
        const Asset* shape = m.mask && m.mask->ready ? m.mask : m.back && m.back->ready ? m.back : nullptr;
        const bool shaped = shape != nullptr;
        if (shaped)
        {
            stencil([&] { picture(shape, { 1, 1, 1, 1 }, 0); });
        }
        if (m.hasTrail && m.ghost > part)
        {
            share(m.fill, m.ghost > 1 ? 1 : m.ghost, { m.trail.r, m.trail.g, m.trail.b, m.trail.a * alpha });
        }
        Color tint = w.color;
        if (m.hasLow && m.lowAt > 0 && part < m.lowAt)
        {
            tint = mix(m.low, w.color, part / m.lowAt);
        }
        tint.a *= alpha;
        share(m.fill, part, tint);
        const bool radial = m.mode == UiMeter::Fill::Radial || m.mode == UiMeter::Fill::RadialBack;
        const bool shining = m.shine && m.shine->ready && part > 0;
        const auto shine = [&]
        {
            const gpu::Blend before = c.blend();
            c.setBlend(m.shineBlend);
            const float at = fmodf(m_time * m.shineSpeed, 1.0f);
            const float shift = (at < 0 ? at + 1 : at) * width;
            picture(m.shine, fade, shift - width);
            picture(m.shine, fade, shift);
            c.setBlend(before);
        };
        if (shining && !radial)
        {
            // Over the filled stretch only, still inside the shape.
            const float from = m.mode == UiMeter::Fill::Left ? 1 - part : m.mode == UiMeter::Fill::Center ? (1 - part) * 0.5f : 0;
            const float top = m.mode == UiMeter::Fill::Up ? 1 - part : 0;
            const bool upright = m.mode == UiMeter::Fill::Up || m.mode == UiMeter::Fill::Down;
            c.push();
            c.clip(x + (upright ? 0 : from * width), y + top * height, upright ? width : part * width, upright ? part * height : height);
            shine();
            c.pop();
        }
        if (m.segments > 1 && m.mode != UiMeter::Fill::Radial && m.mode != UiMeter::Fill::RadialBack)
        {
            const bool upright = m.mode == UiMeter::Fill::Up || m.mode == UiMeter::Fill::Down;
            const Color notch{ 0, 0, 0, 0.6f * alpha };
            for (int i = 1; i < m.segments && i < 100; ++i)
            {
                const float at = static_cast<float>(i) / static_cast<float>(m.segments);
                if (upright) c.rect(x, y + height * at - 1, width, 2, notch);
                else c.rect(x + width * at - 1, y, 2, height, notch);
            }
        }
        if (shining && radial)
        {
            // A dial's filled part is its own shape.
            if (shaped) c.unmask();
            stencil([&] { share(m.fill, part, { 1, 1, 1, 1 }); });
            shine();
            c.unmask();
        }
        else if (shaped)
        {
            c.unmask();
        }
        picture(m.frame, fade, 0);
    }

    void Ui::drawWidget(Canvas& c, Widget& w, float px, float py, float alpha)
    {
        if (!w.paints() || w.style == nullptr)
        {
            return;
        }
        float x = px + w.x+w.translateX+w.animationValues[0], y = py + w.y+w.translateY+w.animationValues[1];
        const UiLook& look = w.look;
        const UiStyle& style = *w.style;
        const float scale=look.scale*w.animationValues[2];
        const bool scaled = fabsf(scale - 1) > 0.001f||w.animationValues[3]!=1||w.animationValues[4]!=0;
        if (scaled)
        {
            c.push();
            c.translate(x + w.w * 0.5f, y + w.h * 0.5f);
            c.setAlpha(c.alpha()*w.animationValues[3]);
            c.rotate(w.animationValues[4]);c.scale(scale,scale);
            c.translate(-(x + w.w * 0.5f), -(y + w.h * 0.5f));
        }
        const bool boxed = w.kind != WidgetKind::Progress && w.kind != WidgetKind::Line && w.kind != WidgetKind::Slider;
        if (boxed || w.kind == WidgetKind::Slider)
        {
            drawBox(c, look, style, x, y, w.w, w.h);
        }
        const float left = x + w.pad(0), top = y + w.pad(1);
        const float inner = w.w - w.pad(0) - w.pad(2), innerH = w.h - w.pad(1) - w.pad(3);
        const Color ink = times(look.text, w.kind == WidgetKind::Image ? Color{ 1, 1, 1, 1 } : w.color);
        switch (w.kind)
        {
        case WidgetKind::Label:
            drawText(c, w, shown(w), left, top, inner, innerH, ink, style.align);
            break;
        case WidgetKind::Image:
            if (w.image && w.image->ready)
            {
                c.image(*w.image, left, top, inner, innerH, w.color);
            }
            break;
        case WidgetKind::Button:
        {
            float textX = left, wide = inner;
            const float tall = w.children.count() ? lineHeight(w) : innerH;
            if (w.image && w.image->ready)
            {
                const float size = lineHeight(w) * 1.2f;
                const float whole = size + (w.text.empty() ? 0 : w.space() + textWidth(w, shown(w)));
                const float from = style.align == Align::Center ? left + (inner - whole) * 0.5f : left;
                c.image(*w.image, from, top + (tall - size) * 0.5f, size, size, w.color);
                textX = from + size + w.space();
                wide = left + inner - textX;
                drawText(c, w, shown(w), textX, top, wide, tall, ink, Align::Left);
            }
            else
            {
                drawText(c, w, shown(w), textX, top, wide, tall, ink, style.align);
            }
            break;
        }
        case WidgetKind::Toggle:
        {
            drawText(c, w, shown(w), left, top, inner, innerH, ink, Align::Left);
            const float sx = left + inner - 54, sy = y + w.h * 0.5f - 14;
            c.roundRect(sx, sy, 54, 28, 14, mix(look.track, look.line, w.amount));
            c.circle(sx + 14 + 26 * w.amount, sy + 14, 10, { 1, 1, 1, look.text.a });
            break;
        }
        case WidgetKind::Slider:
        case WidgetKind::Progress:
        {
            if (w.meter && w.kind == WidgetKind::Progress)
            {
                drawMeter(c, w, left, y, inner, w.h, look.text.a);
                break;
            }
            const bool slider = w.kind == WidgetKind::Slider;
            const float thick = slider ? 8 : w.h;
            const float knob = slider ? 11.0f : 0.0f;
            const float from = left + knob, length = inner - knob * 2;
            const float ty = y + (w.h - thick) * 0.5f;
            const float part = w.amount < 0 ? 0 : w.amount > 1 ? 1 : w.amount;
            if(length>0&&thick>0)c.roundRect(from, ty, length, thick, thick * 0.5f, look.track);
            if (length > 0 && (slider ? length * part > thick : part > 0))
            {
                c.roundRect(from, ty, length * part, thick, thick * 0.5f, look.line);
            }
            if (slider)
            {
                c.circle(from + length * part, y + w.h * 0.5f, knob, { 1, 1, 1, look.text.a });
            }
            break;
        }
        case WidgetKind::Choice:
        {
            const std::string none;
            const std::string& item = w.chosen >= 0 && static_cast<size_t>(w.chosen) < w.items.size() ? w.items[static_cast<size_t>(w.chosen)] : none;
            drawText(c, w, !item.empty() && item[0] == '@' ? word(item.c_str() + 1) : item.c_str(), left + 22, top, inner - 44, innerH, ink, style.align);
            const float cy = y + w.h * 0.5f;
            const Color arrow = faded(ink, m_focus == &w ? 1.0f : 0.5f);
            const Color first = faded(arrow, w.chosen > 0 ? 1.0f : 0.25f), last = faded(arrow, static_cast<size_t>(w.chosen + 1) < w.items.size() ? 1.0f : 0.25f);
            c.triangle({ left, cy }, { left + 11, cy - 8 }, { left + 11, cy + 8 }, first, first, first);
            c.triangle({ left + inner, cy }, { left + inner - 11, cy - 8 }, { left + inner - 11, cy + 8 }, last, last, last);
            break;
        }
        case WidgetKind::Field:
            drawField(c, w, x, y);
            break;
        case WidgetKind::Line:
            c.rect(left, y + w.h * 0.5f - 1, inner, 2, look.line);
            break;
        case WidgetKind::Custom:
            if (asIScriptFunction* f = w.events[static_cast<size_t>(UiEvent::Draw)])
            {
                c.push();
                c.clip(x, y, w.w, w.h);
                const bool ok = m_host.callEvent(f, &c, &w, nullptr);
                c.pop();
                if (!ok && m_error[0] == 0)
                {
                    snprintf(m_error, sizeof(m_error), "%s", m_host.lastError());
                }
            }
            break;
        default:
            break;
        }
        if(w.scaleMode!=UiScaleMode::None)
        {
            if(w.childScale>0&&w.children.count())
            {
                c.push();c.clip(left,top,inner,innerH);
                c.translate(x,y);c.scale(w.childScale,w.childScale);
                drawWidget(c,*w.children[0],0,-w.scroll,alpha);c.pop();
            }
            if(scaled)c.pop();
            return;
        }
        const bool clips = w.kind == WidgetKind::Scroll || w.kind == WidgetKind::List;
        if (clips)
        {
            c.push();
            // Room for what is in it to swell a little.
            c.clip(x - 6, y, w.w + 12, w.h);
        }
        Widget* last = nullptr;
        for (Widget* child : w.children)
        {
            const float cy = child->y+child->translateY+child->animationValues[1] - w.scroll;
            if (clips && (cy > w.h || cy + child->h < 0))
            {
                continue;
            }
            // Over its neighbours, as it swells.
            if (child == m_focus)
            {
                last = child;
                continue;
            }
            drawWidget(c, *child, x, y - w.scroll, alpha);
        }
        if (last)
        {
            drawWidget(c, *last, x, y - w.scroll, alpha);
        }
        if (clips)
        {
            c.pop();
            drawScrollBar(c, w, x, y);
        }
        if (scaled)
        {
            c.pop();
        }
    }

    void Ui::drawDesign(Canvas& c,float x,float y,float w,float h,const char* stateWidget,int state,float timelineTime)
    {
        applyScreenRules(w,h);
        animate(*m_root,1.f,stateWidget&&*stateWidget?find(stateWidget):nullptr,state,timelineTime);
        draw(c,x,y,w,h);
    }

    void Ui::drawAuthored(Canvas& c)
    {
        const bool fill=applyScreenRules(c.pixelWidth(),c.pixelHeight());
        if(m_designResolution>=uiDesignResolutionCount)
        {draw(c,0,0,c.width(),c.height());return;}
        const auto size=uiDesignSize(m_designResolution);
        if(fill&&c.height()>0)
        {
            // The design's height, at the screen's own width: what is held to an edge reaches it.
            const float scale=c.height()/static_cast<float>(size.height);
            c.push();c.scale(scale,scale);
            draw(c,0,0,c.width()/scale,static_cast<float>(size.height));
            c.pop();
            m_inputOffsetX=m_inputOffsetY=0;m_inputScaleX=m_inputScaleY=scale;
            return;
        }
        // Exact 720x480 anamorphic output assumes display-side stretching.
        const float outputAspect=m_designResolution==1&&c.pixelWidth()==720&&c.pixelHeight()==480?size.pixelAspect:1.f;
        const auto viewport=fitUiDesign(0,0,c.width(),c.height(),size,outputAspect);
        c.push();c.clip(viewport.x,viewport.y,viewport.w,viewport.h);
        c.translate(viewport.x,viewport.y);c.scale(viewport.scaleX,viewport.scaleY);
        draw(c,0,0,static_cast<float>(size.width),static_cast<float>(size.height));
        c.pop();
        m_inputOffsetX=viewport.x;m_inputOffsetY=viewport.y;
        m_inputScaleX=viewport.scaleX;m_inputScaleY=viewport.scaleY;
    }

    bool Ui::applyScreenRules(float width, float height)
    {
        u32 widgets=0;
        for(Widget* w=m_all;w;w=w->nextAll)widgets++;
        if(width==m_rulesWidth&&height==m_rulesHeight&&widgets==m_rulesWidgets)return m_rulesFill;
        m_rulesWidth=width;m_rulesHeight=height;m_rulesWidgets=widgets;m_rulesFill=false;
        for(Widget* w=m_all;w;w=w->nextAll)
        {
            if(w->screenRules.empty())continue;
            const struct{const char* name;float* number;} numbers[]={{"width",&w->width},{"height",&w->height},{"minWidth",&w->minWidth},{"maxWidth",&w->maxWidth},
                {"minHeight",&w->minHeight},{"maxHeight",&w->maxHeight},{"translateX",&w->translateX},{"translateY",&w->translateY},{"gap",&w->gap},{"grow",&w->grow}};
            const auto read=[&](const std::string& key)->std::string
            {
                if(key=="visible")return w->visible?"true":"false";
                if(key=="style")return w->styleName;
                for(const auto& n:numbers)if(key==n.name){char text[32];snprintf(text,sizeof(text),"%.9g",static_cast<double>(*n.number));return text;}
                return {};
            };
            const auto write=[&](const std::string& key,const std::string& value)
            {
                if(key=="visible")w->visible=value=="true";
                else if(key=="style"){snprintf(w->styleName,sizeof(w->styleName),"%s",value.c_str());restyle(*w);}
                else for(const auto& n:numbers)if(key==n.name)*n.number=static_cast<float>(atof(value.c_str()));
            };
            // Back to how it was authored, then whatever matches this screen.
            for(const auto& was:w->beforeRules)write(was.first,was.second);
            w->beforeRules.clear();
            ScreenRules rules;std::string error;
            if(!parseScreenRules(w->screenRules,rules,error))continue;
            m_rulesFill=m_rulesFill||rules.fill;
            for(const auto& rule:rules.rules)
            {
                if(!screenCondition(rule.condition,width,height))continue;
                for(const auto& change:rule.set)
                {
                    bool saved=false;
                    for(const auto& was:w->beforeRules)saved=saved||was.first==change.first;
                    if(!saved)w->beforeRules.emplace_back(change.first,read(change.first));
                    write(change.first,change.second);
                }
            }
        }
        m_dirty=true;
        return m_rulesFill;
    }

    void Ui::draw(Canvas& c, float x, float y, float w, float h)
    {
        m_inputOffsetX=m_inputOffsetY=0;m_inputScaleX=m_inputScaleY=1;
        if (x != m_x || y != m_y || w != m_w || h != m_h || !m_drawn)
        {
            m_x = x;
            m_y = y;
            m_w = w;
            m_h = h;
            m_drawn = true;
            m_dirty = true;
        }
        if (m_dirty)
        {
            layout();
        }
        c.push();
        c.translate(x, y - m_lift);
        drawWidget(c, *m_root, 0, 0, 1);
        for (u32 i = 0; i < m_layerCount; i++)
        {
            Layer& layer = m_layers[i];
            const float t = layer.shown * layer.shown * (3 - 2 * layer.shown);
            const float before = c.alpha();
            c.push();
            c.setAlpha(before * t);
            if (layer.dim)
            {
                c.rect(0, 0, m_w, m_h, m_theme.find("shade")->looks[0].back);
            }
            Widget& root = *layer.root;
            const float grow = layer.place == LayerPlace::Center ? 0.94f + 0.06f * t : 1;
            const float cx = root.x + root.w * 0.5f, cy = root.y + root.h * 0.5f;
            c.translate(cx, cy + (layer.place == LayerPlace::Bottom ? (1 - t) * 60 : 0));
            c.scale(grow, grow);
            c.translate(-cx, -cy);
            drawWidget(c, root, 0, 0, t);
            c.pop();
        }
        const UiStyle* style = m_theme.find("toast");
        float at = m_h - 70 - safeArea * m_h;
        for (u32 i = 0; i < m_toastCount; i++)
        {
            const Toast& toast = m_toasts[i];
            const float a = toast.shown < toast.left * 4 ? toast.shown : toast.left * 4;
            const float t = a < 0 ? 0 : a > 1 ? 1 : a;
            if (style && style->font)
            {
                const Vec2 size = m_canvas.measure(*style->font, toast.text);
                const float tw = size.x + style->padding[0] + style->padding[2], th = size.y + style->padding[1] + style->padding[3];
                c.push();
                c.setAlpha(c.alpha() * t);
                drawBox(c, style->looks[0], *style, (m_w - tw) * 0.5f, at - th * 0.5f + (1 - t) * 20, tw, th);
                c.text(*style->font, toast.text, m_w * 0.5f, at - size.y * 0.5f + (1 - t) * 20, style->looks[0].text, Align::Center);
                c.pop();
                at -= (th + 10) * t;
            }
        }
        c.pop();
    }
}
