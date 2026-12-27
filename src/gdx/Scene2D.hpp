#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Input.hpp"
#include "gdx/KotlinCompat.hpp"

#include <any>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace gdx {

namespace Align {
constexpr int center = 1 << 0;
constexpr int top = 1 << 1;
constexpr int bottom = 1 << 2;
constexpr int left = 1 << 3;
constexpr int right = 1 << 4;
constexpr int topLeft = top | left;
constexpr int topRight = top | right;
constexpr int bottomLeft = bottom | left;
constexpr int bottomRight = bottom | right;
} // namespace Align

enum class Touchable { enabled, disabled, childrenOnly };
enum class Scaling { fit, fill, fillX, fillY, stretch, stretchX, stretchY, none };

class Drawable {
public:
    virtual ~Drawable() = default;
    virtual void draw(SpriteBatch& batch, float x, float y, float width, float height) = 0;
    virtual float getLeftWidth() const { return leftWidth_; }
    virtual float getRightWidth() const { return rightWidth_; }
    virtual float getTopHeight() const { return topHeight_; }
    virtual float getBottomHeight() const { return bottomHeight_; }
    virtual float getMinWidth() const { return minWidth_; }
    virtual float getMinHeight() const { return minHeight_; }
    void setLeftWidth(float v) { leftWidth_ = v; }
    void setRightWidth(float v) { rightWidth_ = v; }
    void setTopHeight(float v) { topHeight_ = v; }
    void setBottomHeight(float v) { bottomHeight_ = v; }
    void setMinWidth(float v) { minWidth_ = v; }
    void setMinHeight(float v) { minHeight_ = v; }
    void setPadding(float top, float left, float bottom, float right) {
        topHeight_ = top; leftWidth_ = left; bottomHeight_ = bottom; rightWidth_ = right;
    }

protected:
    float leftWidth_ = 0.0f, rightWidth_ = 0.0f, topHeight_ = 0.0f, bottomHeight_ = 0.0f;
    float minWidth_ = 0.0f, minHeight_ = 0.0f;
};

class ColorDrawable : public Drawable {
public:
    explicit ColorDrawable(Color c = Color::WHITE) : color_(c) {}
    void draw(SpriteBatch& batch, float x, float y, float w, float h) override {
        batch.drawRect(x, y, w, h, color_);
    }
    const Color& getColor() const { return color_; }
    void setColor(const Color& c) { color_ = c; }
private:
    Color color_;
};

class TextureRegionDrawable : public Drawable {
public:
    TextureRegionDrawable() = default;
    explicit TextureRegionDrawable(TextureRegion region);
    void draw(SpriteBatch& batch, float x, float y, float w, float h) override;
    std::shared_ptr<TextureRegionDrawable> tint(const Color& color) const;
    const TextureRegion& getRegion() const { return region_; }
private:
    TextureRegion region_;
    Color tint_ = Color::WHITE;
};

class NinePatchDrawable : public Drawable {
public:
    NinePatchDrawable() = default;
    explicit NinePatchDrawable(NinePatch patch);
    void draw(SpriteBatch& batch, float x, float y, float w, float h) override;
    std::shared_ptr<NinePatchDrawable> tint(const Color& color) const;
private:
    NinePatch patch_;
    Color tint_ = Color::WHITE;
};

class Actor;
class Group;
class Stage;

struct Event {
    Actor* target = nullptr;
    Actor* listenerActor = nullptr;
    bool handled = false;
    bool stopped = false;
    bool cancelled = false;
    virtual ~Event() = default;
    void handle() { handled = true; }
    void stop() { stopped = true; }
    void cancel() { cancelled = true; stopped = true; handled = true; }
};

struct InputEvent : public Event {
    enum class Type {
        touchDown, touchUp, touchDragged, mouseMoved, enter, exit, scrolled,
        keyDown, keyUp, keyTyped
    };
    Type type = Type::touchDown;
    float stageX = 0.0f, stageY = 0.0f;
    float scrollAmountX = 0.0f, scrollAmountY = 0.0f;
    int pointer = 0;
    int button = 0;
    int keyCode = 0;
    char character = 0;
    Actor* relatedActor = nullptr;
};

struct ChangeEvent : public Event {};

struct FocusEvent : public Event {
    enum class Type { keyboard, scroll };
    Type type = Type::keyboard;
    bool focused = false;
    Actor* relatedActor = nullptr;
};

class EventListener {
public:
    virtual ~EventListener() = default;
    virtual bool handle(Event& event) = 0;
};

class InputListener : public EventListener {
public:
    bool handle(Event& event) override;
    virtual bool touchDown(InputEvent&, float, float, int, int) { return false; }
    virtual void touchUp(InputEvent&, float, float, int, int) {}
    virtual void touchDragged(InputEvent&, float, float, int) {}
    virtual bool mouseMoved(InputEvent&, float, float) { return false; }
    virtual void enter(InputEvent&, float, float, int, Actor*) {}
    virtual void exit(InputEvent&, float, float, int, Actor*) {}
    virtual bool scrolled(InputEvent&, float, float, float, float) { return false; }
    virtual bool keyDown(InputEvent&, int) { return false; }
    virtual bool keyUp(InputEvent&, int) { return false; }
    virtual bool keyTyped(InputEvent&, char) { return false; }
};

class ClickListener : public InputListener {
public:
    std::function<void(InputEvent&, float, float)> onClick;
    ClickListener() = default;
    explicit ClickListener(std::function<void()> cb)
        : onClick([c = std::move(cb)](InputEvent&, float, float) { if (c) c(); }) {}
    bool touchDown(InputEvent& ev, float x, float y, int pointer, int button) override;
    void touchUp(InputEvent& ev, float x, float y, int pointer, int button) override;
    virtual void clicked(InputEvent& ev, float x, float y) {
        if (onClick) onClick(ev, x, y);
    }
    bool isPressed() const { return pressed_; }
    bool isOver() const { return over_; }
    int getTapCount() const { return tapCount_; }

private:
    bool pressed_ = false;
    bool over_ = false;
    int tapCount_ = 0;
    int button_ = Input::Buttons::LEFT;
};

class ChangeListener : public EventListener {
public:
    std::function<void(ChangeEvent&, Actor*)> onChanged;
    ChangeListener() = default;
    explicit ChangeListener(std::function<void()> cb)
        : onChanged([c = std::move(cb)](ChangeEvent&, Actor*) { if (c) c(); }) {}
    bool handle(Event& event) override;
    virtual void changed(ChangeEvent& ev, Actor* actor) {
        if (onChanged) onChanged(ev, actor);
    }
};

class Action {
public:
    virtual ~Action() = default;
    virtual bool act(float delta) = 0;
    void setActor(Actor* a) { actor_ = a; }
    Actor* getActor() const { return actor_; }
protected:
    Actor* actor_ = nullptr;
};

namespace Actions {
std::shared_ptr<Action> run(std::function<void()> fn);
std::shared_ptr<Action> delay(float duration, std::shared_ptr<Action> next = nullptr);
std::shared_ptr<Action> fadeIn(float duration);
std::shared_ptr<Action> fadeOut(float duration);
std::shared_ptr<Action> alpha(float targetAlpha, float duration = 0.0f);
std::shared_ptr<Action> moveTo(float x, float y, float duration = 0.0f);
std::shared_ptr<Action> scaleTo(float sx, float sy, float duration = 0.0f);
std::shared_ptr<Action> removeActor();
std::shared_ptr<Action> sequence(std::vector<std::shared_ptr<Action>> actions);
std::shared_ptr<Action> parallel(std::vector<std::shared_ptr<Action>> actions);
} // namespace Actions

class Actor : public std::enable_shared_from_this<Actor> {
public:
    virtual ~Actor() = default;

    virtual void act(float delta);
    virtual void draw(SpriteBatch& batch, float parentAlpha) { (void)batch; (void)parentAlpha; }
    virtual Actor* hit(float x, float y, bool touchable);
    virtual bool fire(Event& event);

    void addListener(std::shared_ptr<EventListener> listener);
    void removeListener(const std::shared_ptr<EventListener>& listener);
    void clearListeners() { listeners_.clear(); }
    const std::vector<std::shared_ptr<EventListener>>& getListeners() const { return listeners_; }

    void addAction(std::shared_ptr<Action> action);
    void clearActions() { actions_.clear(); }
    bool hasActions() const { return !actions_.empty(); }

    bool remove();
    void toFront();
    void toBack();

    float getX() const { return x_; }
    float getY() const { return y_; }
    float getWidth() const { return width_; }
    float getHeight() const { return height_; }
    float getRight() const { return x_ + width_; }
    float getTop() const { return y_ + height_; }
    float getOriginX() const { return originX_; }
    float getOriginY() const { return originY_; }
    float getScaleX() const { return scaleX_; }
    float getScaleY() const { return scaleY_; }
    float getRotation() const { return rotation_; }
    void setX(float x) { x_ = x; }
    void setY(float y) { y_ = y; }
    void setPosition(float x, float y) { x_ = x; y_ = y; }
    void setPosition(float x, float y, int alignment);
    void moveBy(float dx, float dy) { x_ += dx; y_ += dy; }
    virtual void setWidth(float w) { width_ = w; }
    virtual void setHeight(float h) { height_ = h; }
    virtual void setSize(float w, float h) { width_ = w; height_ = h; }
    virtual void setBounds(float x, float y, float w, float h) {
        x_ = x; y_ = y; width_ = w; height_ = h;
    }
    void setOrigin(float ox, float oy) { originX_ = ox; originY_ = oy; }
    void setOrigin(int alignment);
    void setScale(float s) { scaleX_ = s; scaleY_ = s; }
    void setScale(float sx, float sy) { scaleX_ = sx; scaleY_ = sy; }
    void setRotation(float deg) { rotation_ = deg; }

    Color& getColor() { return color_; }
    const Color& getColor() const { return color_; }
    void setColor(const Color& c) { color_ = c; }
    void setColor(float r, float g, float b, float a) { color_.set(r, g, b, a); }

    bool isVisible() const { return visible_; }
    void setVisible(bool v) { visible_ = v; }
    Touchable getTouchable() const { return touchable_; }
    void setTouchable(Touchable t) { touchable_ = t; }
    const std::string& getName() const { return name_; }
    void setName(std::string n) { name_ = std::move(n); }
    void setUserObject(std::any obj) { userObject_ = std::move(obj); }
    const std::any& getUserObject() const { return userObject_; }

    Group* getParent() const { return parent_; }
    Stage* getStage() const { return stage_; }
    virtual void setParent(Group* p) { parent_ = p; }
    virtual void setStage(Stage* s) { stage_ = s; }

    Vector2 localToStageCoordinates(Vector2 local) const;
    Vector2 stageToLocalCoordinates(Vector2 stage) const;

    virtual float getPrefWidth() const { return width_; }
    virtual float getPrefHeight() const { return height_; }
    virtual float getMinWidth() const { return 0.0f; }
    virtual float getMinHeight() const { return 0.0f; }
    virtual void invalidate() {}
    virtual void validate() {}
    virtual void pack() { setSize(getPrefWidth(), getPrefHeight()); validate(); }

protected:
    float x_ = 0.0f, y_ = 0.0f, width_ = 0.0f, height_ = 0.0f;
    float originX_ = 0.0f, originY_ = 0.0f;
    float scaleX_ = 1.0f, scaleY_ = 1.0f, rotation_ = 0.0f;
    Color color_ = Color::WHITE;
    bool visible_ = true;
    Touchable touchable_ = Touchable::enabled;
    std::string name_;
    std::any userObject_;
    Group* parent_ = nullptr;
    Stage* stage_ = nullptr;
    std::vector<std::shared_ptr<EventListener>> listeners_;
    std::vector<std::shared_ptr<Action>> actions_;
};

class Group : public Actor {
public:
    void act(float delta) override;
    void draw(SpriteBatch& batch, float parentAlpha) override;
    Actor* hit(float x, float y, bool touchable) override;
    void setStage(Stage* s) override;

    void addActor(std::shared_ptr<Actor> actor);
    void addActorAt(int index, std::shared_ptr<Actor> actor);
    bool removeActor(Actor* actor);
    virtual void clearChildren();
    bool hasChildren() const { return !children_.empty(); }
    const std::vector<std::shared_ptr<Actor>>& getChildren() const { return children_; }
    std::shared_ptr<Actor> findActor(const std::string& name) const;
    void setTransform(bool transform) { transform_ = transform; }
    bool isTransform() const { return transform_; }
    void setCullingArea(std::optional<Rectangle> area) { cullingArea_ = area; }

protected:
    std::vector<std::shared_ptr<Actor>> children_;
    bool transform_ = true;
    std::optional<Rectangle> cullingArea_;
};

class Widget : public Actor {
public:
    void invalidate() override { needsLayout_ = true; }
    void invalidateHierarchy();
    void validate() override;
    virtual void layout() {}
    void setFillParent(bool fill) { fillParent_ = fill; }
protected:
    bool needsLayout_ = true;
    bool fillParent_ = false;
};

class WidgetGroup : public Group {
public:
    void invalidate() override { needsLayout_ = true; }
    void invalidateHierarchy();
    void validate() override;
    virtual void layout() {}
    void draw(SpriteBatch& batch, float parentAlpha) override;
    void setFillParent(bool fill) { fillParent_ = fill; }
protected:
    bool needsLayout_ = true;
    bool fillParent_ = false;
};

class Cell {
public:
    std::shared_ptr<Actor> actor;
    float padTop_ = 0.0f, padBottom_ = 0.0f, padLeft_ = 0.0f, padRight_ = 0.0f;
    float spaceTop_ = 0.0f, spaceBottom_ = 0.0f, spaceLeft_ = 0.0f, spaceRight_ = 0.0f;
    std::optional<float> width_, height_, minWidth_, minHeight_, maxWidth_, maxHeight_;
    int colspan_ = 1;
    int align_ = Align::center;
    bool expandX_ = false, expandY_ = false;
    float fillX_ = 0.0f, fillY_ = 0.0f;
    bool endRow_ = false;

    Cell& pad(float p) { padTop_ = padBottom_ = padLeft_ = padRight_ = p; return *this; }
    Cell& pad(float t, float l, float b, float r) {
        padTop_ = t; padLeft_ = l; padBottom_ = b; padRight_ = r; return *this;
    }
    Cell& padTop(float v) { padTop_ = v; return *this; }
    Cell& padBottom(float v) { padBottom_ = v; return *this; }
    Cell& padLeft(float v) { padLeft_ = v; return *this; }
    Cell& padRight(float v) { padRight_ = v; return *this; }
    Cell& space(float s) { spaceTop_ = spaceBottom_ = spaceLeft_ = spaceRight_ = s; return *this; }
    Cell& width(float w) { width_ = w; return *this; }
    Cell& height(float h) { height_ = h; return *this; }
    Cell& size(float w, float h) { width_ = w; height_ = h; return *this; }
    Cell& size(float s) { width_ = s; height_ = s; return *this; }
    Cell& minWidth(float w) { minWidth_ = w; return *this; }
    Cell& minHeight(float h) { minHeight_ = h; return *this; }
    Cell& maxWidth(float w) { maxWidth_ = w; return *this; }
    Cell& maxHeight(float h) { maxHeight_ = h; return *this; }
    Cell& colspan(int c) { colspan_ = std::max(1, c); return *this; }
    Cell& align(int a) { align_ = a; return *this; }
    Cell& left() { align_ = (align_ | Align::left) & ~Align::right; return *this; }
    Cell& right() { align_ = (align_ | Align::right) & ~Align::left; return *this; }
    Cell& top() { align_ = (align_ | Align::top) & ~Align::bottom; return *this; }
    Cell& bottom() { align_ = (align_ | Align::bottom) & ~Align::top; return *this; }
    Cell& center() { align_ = Align::center; return *this; }
    Cell& expand() { expandX_ = expandY_ = true; return *this; }
    Cell& expandX() { expandX_ = true; return *this; }
    Cell& expandY() { expandY_ = true; return *this; }
    Cell& fill() { fillX_ = fillY_ = 1.0f; return *this; }
    Cell& fillX() { fillX_ = 1.0f; return *this; }
    Cell& fillY() { fillY_ = 1.0f; return *this; }
    Cell& grow() { expandX_ = expandY_ = true; fillX_ = fillY_ = 1.0f; return *this; }
    Cell& growX() { expandX_ = true; fillX_ = 1.0f; return *this; }
    Cell& growY() { expandY_ = true; fillY_ = 1.0f; return *this; }
    Cell& row() { endRow_ = true; return *this; }
    Cell& setActor(std::shared_ptr<Actor> a);
    void clearActor();
};

class Table : public WidgetGroup {
public:
    Table() = default;
    Cell& add(std::shared_ptr<Actor> actor = nullptr);
    Cell& add(const std::string& text);
    Table& row();
    Cell& defaults() { return defaults_; }
    Table& pad(float p) { padTop_ = padBottom_ = padLeft_ = padRight_ = p; return *this; }
    Table& pad(float t, float l, float b, float r) {
        padTop_ = t; padLeft_ = l; padBottom_ = b; padRight_ = r; return *this;
    }
    Table& align(int a) { align_ = a; return *this; }
    Table& top() { align_ = (align_ | Align::top) & ~Align::bottom; return *this; }
    Table& bottom() { align_ = (align_ | Align::bottom) & ~Align::top; return *this; }
    Table& left() { align_ = (align_ | Align::left) & ~Align::right; return *this; }
    Table& right() { align_ = (align_ | Align::right) & ~Align::left; return *this; }
    Table& center() { align_ = Align::center; return *this; }
    void setBackground(std::shared_ptr<Drawable> bg) { background_ = std::move(bg); }
    std::shared_ptr<Drawable> getBackground() const { return background_; }
    void setClip(bool clip) { clip_ = clip; }
    void clearChildren() override;
    float getPrefWidth() const override;
    float getPrefHeight() const override;
    void layout() override;
    void draw(SpriteBatch& batch, float parentAlpha) override;
    const std::vector<std::unique_ptr<Cell>>& getCells() const { return cells_; }

private:
    std::vector<std::unique_ptr<Cell>> cells_;
    Cell defaults_;
    std::shared_ptr<Drawable> background_;
    float padTop_ = 0.0f, padBottom_ = 0.0f, padLeft_ = 0.0f, padRight_ = 0.0f;
    int align_ = Align::center;
    bool clip_ = false;
};

class Label : public Widget {
public:
    struct LabelStyle {
        std::shared_ptr<BitmapFont> font = std::make_shared<BitmapFont>(18.0f);
        Color fontColor = Color::WHITE;
        std::shared_ptr<Drawable> background;
    };

    explicit Label(std::string text = "");
    Label(std::string text, LabelStyle style);
    const std::string& getText() const { return text_; }
    void setText(std::string t) { text_ = std::move(t); invalidateHierarchy(); }
    void setAlignment(int align) { labelAlign_ = align; }
    void setWrap(bool wrap) { wrap_ = wrap; invalidateHierarchy(); }
    void setFontScale(float scale) { fontScaleX_ = fontScaleY_ = scale; invalidateHierarchy(); }
    void setEllipsis(bool e) { ellipsis_ = e; }
    LabelStyle& getStyle() { return style_; }
    float getPrefWidth() const override;
    float getPrefHeight() const override;
    void draw(SpriteBatch& batch, float parentAlpha) override;

private:
    std::string text_;
    LabelStyle style_;
    int labelAlign_ = Align::left;
    bool wrap_ = false;
    bool ellipsis_ = false;
    float fontScaleX_ = 1.0f, fontScaleY_ = 1.0f;
};

class Image : public Widget {
public:
    Image() = default;
    explicit Image(std::shared_ptr<Drawable> drawable) : drawable_(std::move(drawable)) {}
    explicit Image(TextureRegion region)
        : drawable_(std::make_shared<TextureRegionDrawable>(std::move(region))) {}
    void setDrawable(std::shared_ptr<Drawable> d) { drawable_ = std::move(d); invalidateHierarchy(); }
    std::shared_ptr<Drawable> getDrawable() const { return drawable_; }
    void setScaling(Scaling s) { scaling_ = s; }
    float getPrefWidth() const override { return drawable_ ? drawable_->getMinWidth() : width_; }
    float getPrefHeight() const override { return drawable_ ? drawable_->getMinHeight() : height_; }
    void draw(SpriteBatch& batch, float parentAlpha) override;

private:
    std::shared_ptr<Drawable> drawable_;
    Scaling scaling_ = Scaling::stretch;
};

class Button : public Table {
public:
    struct ButtonStyle {
        std::shared_ptr<Drawable> up;
        std::shared_ptr<Drawable> down;
        std::shared_ptr<Drawable> over;
        std::shared_ptr<Drawable> checked;
        std::shared_ptr<Drawable> disabled;
    };
    Button() = default;
    explicit Button(ButtonStyle style) : style_(std::move(style)) {}
    void setDisabled(bool d) { disabled_ = d; }
    bool isDisabled() const { return disabled_; }
    void setChecked(bool c) { checked_ = c; }
    bool isChecked() const { return checked_; }
    ButtonStyle& getStyle() { return style_; }
    void draw(SpriteBatch& batch, float parentAlpha) override;

protected:
    ButtonStyle style_;
    bool disabled_ = false;
    bool checked_ = false;
};

class TextButton : public Button {
public:
    struct TextButtonStyle : public ButtonStyle {
        std::shared_ptr<BitmapFont> font = std::make_shared<BitmapFont>(18.0f);
        Color fontColor = Color::WHITE;
        Color disabledFontColor = Color::GRAY;
    };
    explicit TextButton(const std::string& text = "");
    TextButton(const std::string& text, TextButtonStyle style);
    void setText(const std::string& text) { if (label_) label_->setText(text); }
    const std::string& getText() const { return label_->getText(); }
    std::shared_ptr<Label> getLabel() const { return label_; }
private:
    std::shared_ptr<Label> label_;
    TextButtonStyle tbStyle_;
};

class CheckBox : public TextButton {
public:
    explicit CheckBox(const std::string& text = "", bool checked = false);
};

class TextField : public Widget {
public:
    explicit TextField(std::string text = "");
    const std::string& getText() const { return text_; }
    void setText(std::string t);
    void setMessageText(std::string msg) { messageText_ = std::move(msg); }
    const std::string& getMessageText() const { return messageText_; }
    void setMaxLength(int maxLen) { maxLength_ = maxLen; }
    void setPasswordMode(bool pw) { passwordMode_ = pw; }
    void setDisabled(bool d) { disabled_ = d; }
    bool isDisabled() const { return disabled_; }
    void setTextFieldListener(std::function<void(TextField&, char)> cb) { listener_ = std::move(cb); }
    float getPrefWidth() const override { return 150.0f; }
    float getPrefHeight() const override { return 32.0f; }
    void draw(SpriteBatch& batch, float parentAlpha) override;

private:
    std::string text_;
    std::string messageText_;
    int maxLength_ = 0;
    bool passwordMode_ = false;
    bool disabled_ = false;
    std::function<void(TextField&, char)> listener_;
};

class Slider : public Widget {
public:
    Slider(float minVal, float maxVal, float stepSize, bool vertical = false);
    float getValue() const { return value_; }
    bool setValue(float v);
    float getMinValue() const { return min_; }
    float getMaxValue() const { return max_; }
    float getStepSize() const { return step_; }
    void setRange(float minVal, float maxVal) { min_ = minVal; max_ = maxVal; setValue(value_); }
    void setDisabled(bool d) { disabled_ = d; }
    bool isDisabled() const { return disabled_; }
    float getPrefWidth() const override { return vertical_ ? 24.0f : 140.0f; }
    float getPrefHeight() const override { return vertical_ ? 140.0f : 24.0f; }

private:
    float min_ = 0.0f, max_ = 1.0f, step_ = 0.1f, value_ = 0.0f;
    bool vertical_ = false;
    bool disabled_ = false;
};

template <typename T>
class SelectBox : public Widget {
public:
    void setItems(std::vector<T> items) {
        items_ = std::move(items);
        if (!items_.empty()) selectedIndex_ = 0;
        else selectedIndex_ = -1;
    }
    const std::vector<T>& getItems() const { return items_; }
    void setSelectedIndex(int idx) {
        if (idx >= 0 && idx < static_cast<int>(items_.size())) {
            selectedIndex_ = idx;
            ChangeEvent ev;
            fire(ev);
        }
    }
    int getSelectedIndex() const { return selectedIndex_; }
    void setSelected(const T& item) {
        for (int i = 0; i < static_cast<int>(items_.size()); ++i) {
            if (items_[static_cast<std::size_t>(i)] == item) {
                setSelectedIndex(i);
                return;
            }
        }
    }
    std::optional<T> getSelected() const {
        if (selectedIndex_ >= 0 && selectedIndex_ < static_cast<int>(items_.size()))
            return items_[static_cast<std::size_t>(selectedIndex_)];
        return std::nullopt;
    }
    float getPrefWidth() const override { return 160.0f; }
    float getPrefHeight() const override { return 34.0f; }

private:
    std::vector<T> items_;
    int selectedIndex_ = -1;
};

class ScrollPane : public WidgetGroup {
public:
    explicit ScrollPane(std::shared_ptr<Actor> actor = nullptr);
    void setActor(std::shared_ptr<Actor> actor);
    std::shared_ptr<Actor> getActor() const { return widget_; }
    void setScrollingDisabled(bool x, bool y) { disableX_ = x; disableY_ = y; }
    void setFadeScrollBars(bool fade) { fadeScrollBars_ = fade; }
    void setOverscroll(bool x, bool y) { overscrollX_ = x; overscrollY_ = y; }
    void setForceScroll(bool x, bool y) { forceX_ = x; forceY_ = y; }
    void setScrollX(float px) { scrollX_ = std::max(0.0f, px); }
    void setScrollY(float px) { scrollY_ = std::max(0.0f, px); }
    float getScrollX() const { return scrollX_; }
    float getScrollY() const { return scrollY_; }
    float getMaxX() const;
    float getMaxY() const;
    void scrollTo(float x, float y, float w, float h, bool centerX = false, bool centerY = false);
    void updateVisualScroll() {}
    void layout() override;

private:
    std::shared_ptr<Actor> widget_;
    float scrollX_ = 0.0f, scrollY_ = 0.0f;
    bool disableX_ = false, disableY_ = false;
    bool fadeScrollBars_ = true;
    bool overscrollX_ = true, overscrollY_ = true;
    bool forceX_ = false, forceY_ = false;
};

class Stack : public WidgetGroup {
public:
    void layout() override;
    float getPrefWidth() const override;
    float getPrefHeight() const override;
};

class Container : public WidgetGroup {
public:
    explicit Container(std::shared_ptr<Actor> actor = nullptr);
    void setActor(std::shared_ptr<Actor> actor);
    std::shared_ptr<Actor> getActor() const { return actor_; }
    Container& pad(float p) { pad_ = p; return *this; }
    Container& fill() { fill_ = true; return *this; }
    void layout() override;
private:
    std::shared_ptr<Actor> actor_;
    float pad_ = 0.0f;
    bool fill_ = false;
};

class Skin {
public:
    std::shared_ptr<BitmapFont> defaultFont = std::make_shared<BitmapFont>(18.0f);
    std::unordered_map<std::string, Color> colors;
    std::unordered_map<std::string, std::shared_ptr<Drawable>> drawables;

    void add(const std::string& name, Color c) { colors[name] = c; }
    void add(const std::string& name, std::shared_ptr<Drawable> d) { drawables[name] = std::move(d); }
    Color getColor(const std::string& name) const {
        auto it = colors.find(name);
        return it != colors.end() ? it->second : Color::WHITE;
    }
    std::shared_ptr<Drawable> getDrawable(const std::string& name) const {
        auto it = drawables.find(name);
        return it != drawables.end() ? it->second : std::make_shared<ColorDrawable>(Color::DARK_GRAY);
    }
};

class Stage : public InputProcessor {
public:
    explicit Stage(std::shared_ptr<Viewport> viewport = nullptr);
    void act(float delta);
    void draw();
    void dispose() { root_->clearChildren(); }
    void clear() { root_->clearChildren(); }

    void addActor(std::shared_ptr<Actor> actor) { root_->addActor(std::move(actor)); }
    void addAction(std::shared_ptr<Action> action) { root_->addAction(std::move(action)); }
    std::shared_ptr<Group> getRoot() const { return root_; }
    std::shared_ptr<Viewport> getViewport() const { return viewport_; }
    std::shared_ptr<OrthographicCamera> getCamera() const { return viewport_->getCamera(); }
    float getWidth() const { return viewport_->getWorldWidth(); }
    float getHeight() const { return viewport_->getWorldHeight(); }

    void setKeyboardFocus(Actor* actor) { keyboardFocus_ = actor; }
    Actor* getKeyboardFocus() const { return keyboardFocus_; }
    void setScrollFocus(Actor* actor) { scrollFocus_ = actor; }
    Actor* getScrollFocus() const { return scrollFocus_; }
    Actor* hit(float stageX, float stageY, bool touchable) {
        return root_->hit(stageX, stageY, touchable);
    }

    bool keyDown(int keycode) override;
    bool keyUp(int keycode) override;
    bool keyTyped(char ch) override;
    bool touchDown(int screenX, int screenY, int pointer, int button) override;
    bool touchUp(int screenX, int screenY, int pointer, int button) override;
    bool touchDragged(int screenX, int screenY, int pointer) override;
    bool mouseMoved(int screenX, int screenY) override;
    bool scrolled(float amountX, float amountY) override;

private:
    std::shared_ptr<Viewport> viewport_;
    std::shared_ptr<Group> root_;
    SpriteBatch batch_;
    Actor* keyboardFocus_ = nullptr;
    Actor* scrollFocus_ = nullptr;
    Actor* touchFocus_ = nullptr;
};

} // namespace gdx
