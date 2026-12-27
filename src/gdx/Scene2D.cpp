#include "gdx/Scene2D.hpp"

#include <algorithm>
#include <cmath>

namespace gdx {

TextureRegionDrawable::TextureRegionDrawable(TextureRegion region) : region_(std::move(region)) {
    minWidth_ = static_cast<float>(region_.getRegionWidth());
    minHeight_ = static_cast<float>(region_.getRegionHeight());
}

void TextureRegionDrawable::draw(SpriteBatch& batch, float x, float y, float w, float h) {
    batch.setColor(tint_);
    batch.draw(region_, x, y, w, h);
}

std::shared_ptr<TextureRegionDrawable> TextureRegionDrawable::tint(const Color& color) const {
    auto copy = std::make_shared<TextureRegionDrawable>(*this);
    copy->tint_ = color;
    return copy;
}

NinePatchDrawable::NinePatchDrawable(NinePatch patch) : patch_(std::move(patch)) {
    leftWidth_ = static_cast<float>(patch_.getLeftWidth());
    rightWidth_ = static_cast<float>(patch_.getRightWidth());
    topHeight_ = static_cast<float>(patch_.getTopHeight());
    bottomHeight_ = static_cast<float>(patch_.getBottomHeight());
    minWidth_ = patch_.getTotalWidth();
    minHeight_ = patch_.getTotalHeight();
}

void NinePatchDrawable::draw(SpriteBatch& batch, float x, float y, float w, float h) {
    batch.setColor(tint_);
    batch.draw(patch_, x, y, w, h);
}

std::shared_ptr<NinePatchDrawable> NinePatchDrawable::tint(const Color& color) const {
    auto copy = std::make_shared<NinePatchDrawable>(*this);
    copy->tint_ = color;
    return copy;
}

bool InputListener::handle(Event& event) {
    auto* ie = dynamic_cast<InputEvent*>(&event);
    if (!ie) return false;
    Vector2 local{ie->stageX, ie->stageY};
    if (ie->listenerActor) local = ie->listenerActor->stageToLocalCoordinates(local);
    switch (ie->type) {
        case InputEvent::Type::touchDown:
            return touchDown(*ie, local.x, local.y, ie->pointer, ie->button);
        case InputEvent::Type::touchUp:
            touchUp(*ie, local.x, local.y, ie->pointer, ie->button);
            return true;
        case InputEvent::Type::touchDragged:
            touchDragged(*ie, local.x, local.y, ie->pointer);
            return true;
        case InputEvent::Type::mouseMoved:
            return mouseMoved(*ie, local.x, local.y);
        case InputEvent::Type::enter:
            enter(*ie, local.x, local.y, ie->pointer, ie->relatedActor);
            return false;
        case InputEvent::Type::exit:
            exit(*ie, local.x, local.y, ie->pointer, ie->relatedActor);
            return false;
        case InputEvent::Type::scrolled:
            return scrolled(*ie, local.x, local.y, ie->scrollAmountX, ie->scrollAmountY);
        case InputEvent::Type::keyDown:
            return keyDown(*ie, ie->keyCode);
        case InputEvent::Type::keyUp:
            return keyUp(*ie, ie->keyCode);
        case InputEvent::Type::keyTyped:
            return keyTyped(*ie, ie->character);
    }
    return false;
}

bool ClickListener::touchDown(InputEvent&, float, float, int, int button) {
    if (pressed_) return false;
    if (button_ != -1 && button != button_) return false;
    pressed_ = true;
    return true;
}

void ClickListener::touchUp(InputEvent& ev, float x, float y, int, int button) {
    if (!pressed_) return;
    pressed_ = false;
    if (button_ == -1 || button == button_) {
        ++tapCount_;
        clicked(ev, x, y);
    }
}

bool ChangeListener::handle(Event& event) {
    auto* ce = dynamic_cast<ChangeEvent*>(&event);
    if (!ce) return false;
    changed(*ce, ce->target);
    return false;
}

namespace {

class RunnableAction : public Action {
public:
    explicit RunnableAction(std::function<void()> fn) : fn_(std::move(fn)) {}
    bool act(float) override {
        if (!ran_) { ran_ = true; if (fn_) fn_(); }
        return true;
    }
private:
    std::function<void()> fn_;
    bool ran_ = false;
};

class DelayAction : public Action {
public:
    DelayAction(float dur, std::shared_ptr<Action> next) : dur_(dur), next_(std::move(next)) {}
    bool act(float delta) override {
        elapsed_ += delta;
        if (elapsed_ < dur_) return false;
        if (next_) {
            next_->setActor(actor_);
            return next_->act(elapsed_ - dur_);
        }
        return true;
    }
private:
    float dur_ = 0.0f, elapsed_ = 0.0f;
    std::shared_ptr<Action> next_;
};

class AlphaAction : public Action {
public:
    AlphaAction(float target, float dur) : target_(target), dur_(dur) {}
    bool act(float delta) override {
        if (!actor_) return true;
        if (!started_) { started_ = true; start_ = actor_->getColor().a; }
        elapsed_ += delta;
        float t = dur_ <= 0.0f ? 1.0f : MathUtils::clamp(elapsed_ / dur_, 0.0f, 1.0f);
        actor_->getColor().a = MathUtils::lerp(start_, target_, t);
        return t >= 1.0f;
    }
private:
    float target_ = 1.0f, start_ = 1.0f, dur_ = 0.0f, elapsed_ = 0.0f;
    bool started_ = false;
};

class MoveToAction : public Action {
public:
    MoveToAction(float tx, float ty, float dur) : tx_(tx), ty_(ty), dur_(dur) {}
    bool act(float delta) override {
        if (!actor_) return true;
        if (!started_) { started_ = true; sx_ = actor_->getX(); sy_ = actor_->getY(); }
        elapsed_ += delta;
        float t = dur_ <= 0.0f ? 1.0f : MathUtils::clamp(elapsed_ / dur_, 0.0f, 1.0f);
        actor_->setPosition(MathUtils::lerp(sx_, tx_, t), MathUtils::lerp(sy_, ty_, t));
        return t >= 1.0f;
    }
private:
    float sx_ = 0.0f, sy_ = 0.0f, tx_ = 0.0f, ty_ = 0.0f, dur_ = 0.0f, elapsed_ = 0.0f;
    bool started_ = false;
};

class ScaleToAction : public Action {
public:
    ScaleToAction(float tsx, float tsy, float dur) : tsx_(tsx), tsy_(tsy), dur_(dur) {}
    bool act(float delta) override {
        if (!actor_) return true;
        if (!started_) { started_ = true; sx_ = actor_->getScaleX(); sy_ = actor_->getScaleY(); }
        elapsed_ += delta;
        float t = dur_ <= 0.0f ? 1.0f : MathUtils::clamp(elapsed_ / dur_, 0.0f, 1.0f);
        actor_->setScale(MathUtils::lerp(sx_, tsx_, t), MathUtils::lerp(sy_, tsy_, t));
        return t >= 1.0f;
    }
private:
    float sx_ = 1.0f, sy_ = 1.0f, tsx_ = 1.0f, tsy_ = 1.0f, dur_ = 0.0f, elapsed_ = 0.0f;
    bool started_ = false;
};

class SequenceAction : public Action {
public:
    explicit SequenceAction(std::vector<std::shared_ptr<Action>> acts) : acts_(std::move(acts)) {}
    bool act(float delta) override {
        while (idx_ < acts_.size()) {
            if (!acts_[idx_]) { ++idx_; continue; }
            acts_[idx_]->setActor(actor_);
            if (!acts_[idx_]->act(delta)) return false;
            ++idx_;
        }
        return true;
    }
private:
    std::vector<std::shared_ptr<Action>> acts_;
    std::size_t idx_ = 0;
};

class ParallelAction : public Action {
public:
    explicit ParallelAction(std::vector<std::shared_ptr<Action>> acts) : acts_(std::move(acts)) {}
    bool act(float delta) override {
        bool allDone = true;
        for (auto& a : acts_) {
            if (!a) continue;
            a->setActor(actor_);
            if (!a->act(delta)) allDone = false;
        }
        return allDone;
    }
private:
    std::vector<std::shared_ptr<Action>> acts_;
};

} // namespace

namespace Actions {
std::shared_ptr<Action> run(std::function<void()> fn) {
    return std::make_shared<RunnableAction>(std::move(fn));
}
std::shared_ptr<Action> delay(float duration, std::shared_ptr<Action> next) {
    return std::make_shared<DelayAction>(duration, std::move(next));
}
std::shared_ptr<Action> fadeIn(float duration) {
    return std::make_shared<AlphaAction>(1.0f, duration);
}
std::shared_ptr<Action> fadeOut(float duration) {
    return std::make_shared<AlphaAction>(0.0f, duration);
}
std::shared_ptr<Action> alpha(float targetAlpha, float duration) {
    return std::make_shared<AlphaAction>(targetAlpha, duration);
}
std::shared_ptr<Action> moveTo(float x, float y, float duration) {
    return std::make_shared<MoveToAction>(x, y, duration);
}
std::shared_ptr<Action> scaleTo(float sx, float sy, float duration) {
    return std::make_shared<ScaleToAction>(sx, sy, duration);
}
std::shared_ptr<Action> removeActor() {
    class RemoveAct : public Action {
    public:
        bool act(float) override { if (actor_) actor_->remove(); return true; }
    };
    return std::make_shared<RemoveAct>();
}
std::shared_ptr<Action> sequence(std::vector<std::shared_ptr<Action>> actions) {
    return std::make_shared<SequenceAction>(std::move(actions));
}
std::shared_ptr<Action> parallel(std::vector<std::shared_ptr<Action>> actions) {
    return std::make_shared<ParallelAction>(std::move(actions));
}
} // namespace Actions

void Actor::act(float delta) {
    auto copy = actions_;
    actions_.clear();
    for (auto& a : copy) {
        if (!a) continue;
        a->setActor(this);
        if (!a->act(delta)) actions_.push_back(a);
    }
}

Actor* Actor::hit(float x, float y, bool touchable) {
    if (touchable && touchable_ != Touchable::enabled) return nullptr;
    if (!visible_) return nullptr;
    return (x >= 0.0f && x < width_ && y >= 0.0f && y < height_) ? this : nullptr;
}

bool Actor::fire(Event& event) {
    if (!event.target) event.target = this;
    std::vector<Actor*> ancestors;
    for (Actor* cur = this; cur != nullptr; cur = cur->getParent()) ancestors.push_back(cur);
    for (Actor* cur : ancestors) {
        event.listenerActor = cur;
        auto listenersCopy = cur->listeners_;
        for (auto& l : listenersCopy) {
            if (l && l->handle(event)) event.handle();
            if (event.stopped) break;
        }
        if (event.stopped) break;
    }
    return event.cancelled;
}

void Actor::addListener(std::shared_ptr<EventListener> listener) {
    if (listener) listeners_.push_back(std::move(listener));
}

void Actor::removeListener(const std::shared_ptr<EventListener>& listener) {
    listeners_.erase(std::remove(listeners_.begin(), listeners_.end(), listener), listeners_.end());
}

void Actor::addAction(std::shared_ptr<Action> action) {
    if (action) {
        action->setActor(this);
        actions_.push_back(std::move(action));
    }
}

bool Actor::remove() {
    if (parent_) return parent_->removeActor(this);
    return false;
}

void Actor::toFront() {
    if (!parent_) return;
    auto self = shared_from_this();
    parent_->removeActor(this);
    parent_->addActor(self);
}

void Actor::toBack() {
    if (!parent_) return;
    auto self = shared_from_this();
    parent_->removeActor(this);
    parent_->addActorAt(0, self);
}

void Actor::setPosition(float x, float y, int alignment) {
    if ((alignment & Align::right) != 0) x -= width_;
    else if ((alignment & Align::left) == 0) x -= width_ * 0.5f;
    if ((alignment & Align::top) != 0) y -= height_;
    else if ((alignment & Align::bottom) == 0) y -= height_ * 0.5f;
    x_ = x; y_ = y;
}

void Actor::setOrigin(int alignment) {
    if ((alignment & Align::left) != 0) originX_ = 0.0f;
    else if ((alignment & Align::right) != 0) originX_ = width_;
    else originX_ = width_ * 0.5f;
    if ((alignment & Align::bottom) != 0) originY_ = 0.0f;
    else if ((alignment & Align::top) != 0) originY_ = height_;
    else originY_ = height_ * 0.5f;
}

Vector2 Actor::localToStageCoordinates(Vector2 local) const {
    for (const Actor* cur = this; cur != nullptr; cur = cur->parent_) {
        local.x += cur->x_;
        local.y += cur->y_;
    }
    return local;
}

Vector2 Actor::stageToLocalCoordinates(Vector2 stage) const {
    for (const Actor* cur = this; cur != nullptr; cur = cur->parent_) {
        stage.x -= cur->x_;
        stage.y -= cur->y_;
    }
    return stage;
}

void Group::act(float delta) {
    Actor::act(delta);
    auto snapshot = children_;
    for (auto& c : snapshot) if (c) c->act(delta);
}

void Group::draw(SpriteBatch& batch, float parentAlpha) {
    if (!visible_) return;
    const float alpha = parentAlpha * color_.a;
    for (auto& c : children_) {
        if (c && c->isVisible()) c->draw(batch, alpha);
    }
}

Actor* Group::hit(float x, float y, bool touchable) {
    if (touchable && touchable_ == Touchable::disabled) return nullptr;
    if (!visible_) return nullptr;
    for (auto it = children_.rbegin(); it != children_.rend(); ++it) {
        auto& c = *it;
        if (!c || !c->isVisible()) continue;
        Actor* hitActor = c->hit(x - c->getX(), y - c->getY(), touchable);
        if (hitActor) return hitActor;
    }
    return Actor::hit(x, y, touchable);
}

void Group::setStage(Stage* s) {
    Actor::setStage(s);
    for (auto& c : children_) if (c) c->setStage(s);
}

void Group::addActor(std::shared_ptr<Actor> actor) {
    if (!actor) return;
    if (actor->getParent() && actor->getParent() != this) actor->remove();
    actor->setParent(this);
    actor->setStage(stage_);
    children_.push_back(std::move(actor));
}

void Group::addActorAt(int index, std::shared_ptr<Actor> actor) {
    if (!actor) return;
    if (actor->getParent() && actor->getParent() != this) actor->remove();
    actor->setParent(this);
    actor->setStage(stage_);
    int clamped = MathUtils::clamp(index, 0, static_cast<int>(children_.size()));
    children_.insert(children_.begin() + clamped, std::move(actor));
}

bool Group::removeActor(Actor* actor) {
    auto it = std::find_if(children_.begin(), children_.end(),
                           [actor](const std::shared_ptr<Actor>& p) { return p.get() == actor; });
    if (it == children_.end()) return false;
    (*it)->setParent(nullptr);
    (*it)->setStage(nullptr);
    children_.erase(it);
    return true;
}

void Group::clearChildren() {
    for (auto& c : children_) {
        if (c) { c->setParent(nullptr); c->setStage(nullptr); }
    }
    children_.clear();
}

std::shared_ptr<Actor> Group::findActor(const std::string& targetName) const {
    for (const auto& c : children_) {
        if (!c) continue;
        if (c->getName() == targetName) return c;
        if (auto g = std::dynamic_pointer_cast<Group>(c)) {
            if (auto found = g->findActor(targetName)) return found;
        }
    }
    return nullptr;
}

void Widget::invalidateHierarchy() {
    invalidate();
    if (parent_) parent_->invalidate();
}

void Widget::validate() {
    if (fillParent_ && parent_) setSize(parent_->getWidth(), parent_->getHeight());
    if (!needsLayout_) return;
    needsLayout_ = false;
    layout();
}

void WidgetGroup::invalidateHierarchy() {
    invalidate();
    if (parent_) parent_->invalidate();
}

void WidgetGroup::validate() {
    if (fillParent_ && parent_) setSize(parent_->getWidth(), parent_->getHeight());
    if (!needsLayout_) return;
    needsLayout_ = false;
    layout();
}

void WidgetGroup::draw(SpriteBatch& batch, float parentAlpha) {
    validate();
    Group::draw(batch, parentAlpha);
}

Cell& Cell::setActor(std::shared_ptr<Actor> a) { actor = std::move(a); return *this; }
void Cell::clearActor() { actor.reset(); }

Cell& Table::add(std::shared_ptr<Actor> actor) {
    auto cell = std::make_unique<Cell>(defaults_);
    cell->endRow_ = false;
    cell->actor = actor;
    if (actor) addActor(actor);
    cells_.push_back(std::move(cell));
    invalidateHierarchy();
    return *cells_.back();
}

Cell& Table::add(const std::string& text) {
    return add(std::make_shared<Label>(text));
}

Table& Table::row() {
    if (!cells_.empty()) cells_.back()->endRow_ = true;
    return *this;
}

void Table::clearChildren() {
    WidgetGroup::clearChildren();
    cells_.clear();
    invalidateHierarchy();
}

float Table::getPrefWidth() const {
    float maxRowW = 0.0f;
    float curRowW = 0.0f;
    for (const auto& cell : cells_) {
        float cw = cell->width_.value_or(cell->actor ? cell->actor->getPrefWidth() : 0.0f);
        if (cell->minWidth_) cw = std::max(cw, *cell->minWidth_);
        if (cell->maxWidth_) cw = std::min(cw, *cell->maxWidth_);
        curRowW += cw + cell->padLeft_ + cell->padRight_;
        if (cell->endRow_) {
            maxRowW = std::max(maxRowW, curRowW);
            curRowW = 0.0f;
        }
    }
    maxRowW = std::max(maxRowW, curRowW);
    return maxRowW + padLeft_ + padRight_;
}

float Table::getPrefHeight() const {
    float totalH = 0.0f;
    float curRowH = 0.0f;
    for (const auto& cell : cells_) {
        float ch = cell->height_.value_or(cell->actor ? cell->actor->getPrefHeight() : 0.0f);
        if (cell->minHeight_) ch = std::max(ch, *cell->minHeight_);
        if (cell->maxHeight_) ch = std::min(ch, *cell->maxHeight_);
        curRowH = std::max(curRowH, ch + cell->padTop_ + cell->padBottom_);
        if (cell->endRow_) {
            totalH += curRowH;
            curRowH = 0.0f;
        }
    }
    totalH += curRowH;
    return totalH + padTop_ + padBottom_;
}

void Table::layout() {
    std::vector<std::vector<Cell*>> rows;
    rows.emplace_back();
    for (auto& c : cells_) {
        rows.back().push_back(c.get());
        if (c->endRow_) rows.emplace_back();
    }
    if (!rows.empty() && rows.back().empty()) rows.pop_back();

    float yCursor = height_ - padTop_;
    for (auto& r : rows) {
        float rowH = 0.0f;
        for (Cell* cell : r) {
            float ch = cell->height_.value_or(cell->actor ? cell->actor->getPrefHeight() : 0.0f);
            rowH = std::max(rowH, ch + cell->padTop_ + cell->padBottom_);
        }
        yCursor -= rowH;
        float xCursor = padLeft_;
        for (Cell* cell : r) {
            float cw = cell->width_.value_or(cell->actor ? cell->actor->getPrefWidth() : 0.0f);
            float ch = cell->height_.value_or(cell->actor ? cell->actor->getPrefHeight() : 0.0f);
            if (cell->actor) {
                cell->actor->setBounds(xCursor + cell->padLeft_, yCursor + cell->padBottom_, cw, ch);
                cell->actor->validate();
            }
            xCursor += cw + cell->padLeft_ + cell->padRight_;
        }
    }
}

void Table::draw(SpriteBatch& batch, float parentAlpha) {
    validate();
    if (background_) background_->draw(batch, x_, y_, width_, height_);
    Group::draw(batch, parentAlpha);
}

Label::Label(std::string text) : Label(std::move(text), LabelStyle{}) {}

Label::Label(std::string text, LabelStyle style)
    : text_(std::move(text)), style_(std::move(style)) {
    setSize(getPrefWidth(), getPrefHeight());
}

float Label::getPrefWidth() const {
    if (!style_.font) return static_cast<float>(text_.size()) * 8.0f;
    return style_.font->measureTextWidth(text_) * fontScaleX_;
}

float Label::getPrefHeight() const {
    if (!style_.font) return 20.0f;
    return style_.font->measureTextHeight(text_, wrap_ ? width_ : 0.0f) * fontScaleY_;
}

void Label::draw(SpriteBatch& batch, float parentAlpha) {
    if (!visible_) return;
    if (style_.background) style_.background->draw(batch, x_, y_, width_, height_);
    if (style_.font) {
        Color tint = style_.fontColor;
        tint.mul(color_);
        tint.a *= parentAlpha;
        batch.drawText(*style_.font, text_, x_, y_, tint);
    }
}

void Image::draw(SpriteBatch& batch, float) {
    if (visible_ && drawable_) drawable_->draw(batch, x_, y_, width_, height_);
}

void Button::draw(SpriteBatch& batch, float parentAlpha) {
    auto bg = disabled_ && style_.disabled ? style_.disabled
            : checked_ && style_.checked ? style_.checked
            : style_.up;
    if (bg) bg->draw(batch, x_, y_, width_, height_);
    Table::draw(batch, parentAlpha);
}

TextButton::TextButton(const std::string& text) : TextButton(text, TextButtonStyle{}) {}

TextButton::TextButton(const std::string& text, TextButtonStyle style)
    : Button(style), tbStyle_(std::move(style)) {
    Label::LabelStyle ls;
    ls.font = tbStyle_.font;
    ls.fontColor = tbStyle_.fontColor;
    label_ = std::make_shared<Label>(text, ls);
    add(label_).pad(6.0f);
    pack();
}

CheckBox::CheckBox(const std::string& text, bool checked) : TextButton(text) {
    setChecked(checked);
}

TextField::TextField(std::string text) : text_(std::move(text)) {
    setSize(getPrefWidth(), getPrefHeight());
}

void TextField::setText(std::string t) {
    if (maxLength_ > 0 && static_cast<int>(t.size()) > maxLength_)
        t.resize(static_cast<std::size_t>(maxLength_));
    text_ = std::move(t);
    ChangeEvent ev;
    fire(ev);
}

void TextField::draw(SpriteBatch& batch, float) {
    if (visible_) batch.drawRect(x_, y_, width_, height_, Color::DARK_GRAY);
}

Slider::Slider(float minVal, float maxVal, float stepSize, bool vertical)
    : min_(minVal), max_(maxVal), step_(stepSize > 0.0f ? stepSize : 0.01f),
      value_(minVal), vertical_(vertical) {
    setSize(getPrefWidth(), getPrefHeight());
}

bool Slider::setValue(float v) {
    float clamped = MathUtils::clamp(v, min_, max_);
    if (step_ > 0.0f) clamped = min_ + std::round((clamped - min_) / step_) * step_;
    clamped = MathUtils::clamp(clamped, min_, max_);
    if (MathUtils::isEqual(clamped, value_)) return false;
    value_ = clamped;
    ChangeEvent ev;
    fire(ev);
    return true;
}

ScrollPane::ScrollPane(std::shared_ptr<Actor> actor) {
    if (actor) setActor(std::move(actor));
}

void ScrollPane::setActor(std::shared_ptr<Actor> actor) {
    clearChildren();
    widget_ = std::move(actor);
    if (widget_) addActor(widget_);
    invalidateHierarchy();
}

float ScrollPane::getMaxX() const {
    return widget_ ? std::max(0.0f, widget_->getPrefWidth() - width_) : 0.0f;
}

float ScrollPane::getMaxY() const {
    return widget_ ? std::max(0.0f, widget_->getPrefHeight() - height_) : 0.0f;
}

void ScrollPane::scrollTo(float x, float y, float w, float h, bool centerX, bool centerY) {
    if (centerX) scrollX_ = MathUtils::clamp(x + w * 0.5f - width_ * 0.5f, 0.0f, getMaxX());
    if (centerY) scrollY_ = MathUtils::clamp(y + h * 0.5f - height_ * 0.5f, 0.0f, getMaxY());
}

void ScrollPane::layout() {
    if (widget_) {
        widget_->setBounds(-scrollX_, -scrollY_,
                           std::max(width_, widget_->getPrefWidth()),
                           std::max(height_, widget_->getPrefHeight()));
        widget_->validate();
    }
}

void Stack::layout() {
    for (auto& c : children_) {
        if (c) { c->setBounds(0.0f, 0.0f, width_, height_); c->validate(); }
    }
}

float Stack::getPrefWidth() const {
    float m = 0.0f;
    for (const auto& c : children_) if (c) m = std::max(m, c->getPrefWidth());
    return m;
}

float Stack::getPrefHeight() const {
    float m = 0.0f;
    for (const auto& c : children_) if (c) m = std::max(m, c->getPrefHeight());
    return m;
}

Container::Container(std::shared_ptr<Actor> actor) {
    if (actor) setActor(std::move(actor));
}

void Container::setActor(std::shared_ptr<Actor> actor) {
    clearChildren();
    actor_ = std::move(actor);
    if (actor_) addActor(actor_);
    invalidateHierarchy();
}

void Container::layout() {
    if (!actor_) return;
    if (fill_) actor_->setBounds(pad_, pad_, std::max(0.0f, width_ - pad_ * 2.0f),
                                 std::max(0.0f, height_ - pad_ * 2.0f));
    else actor_->setBounds(pad_, pad_, actor_->getPrefWidth(), actor_->getPrefHeight());
    actor_->validate();
}

Stage::Stage(std::shared_ptr<Viewport> viewport)
    : viewport_(viewport ? std::move(viewport) : std::make_shared<Viewport>(1280.0f, 720.0f)),
      root_(std::make_shared<Group>()) {
    root_->setStage(this);
    root_->setSize(viewport_->getWorldWidth(), viewport_->getWorldHeight());
}

void Stage::act(float delta) { root_->act(delta); }

void Stage::draw() {
    batch_.begin();
    root_->draw(batch_, 1.0f);
    batch_.end();
}

bool Stage::keyDown(int keycode) {
    Actor* target = keyboardFocus_ ? keyboardFocus_ : root_.get();
    InputEvent ev;
    ev.type = InputEvent::Type::keyDown;
    ev.keyCode = keycode;
    return target->fire(ev);
}

bool Stage::keyUp(int keycode) {
    Actor* target = keyboardFocus_ ? keyboardFocus_ : root_.get();
    InputEvent ev;
    ev.type = InputEvent::Type::keyUp;
    ev.keyCode = keycode;
    return target->fire(ev);
}

bool Stage::keyTyped(char ch) {
    Actor* target = keyboardFocus_ ? keyboardFocus_ : root_.get();
    InputEvent ev;
    ev.type = InputEvent::Type::keyTyped;
    ev.character = ch;
    return target->fire(ev);
}

bool Stage::touchDown(int screenX, int screenY, int pointer, int button) {
    Vector2 coords = viewport_->unproject({static_cast<float>(screenX), static_cast<float>(screenY)});
    Actor* target = hit(coords.x, coords.y, true);
    if (!target) target = root_.get();
    touchFocus_ = target;
    InputEvent ev;
    ev.type = InputEvent::Type::touchDown;
    ev.stageX = coords.x; ev.stageY = coords.y;
    ev.pointer = pointer; ev.button = button;
    return target->fire(ev);
}

bool Stage::touchUp(int screenX, int screenY, int pointer, int button) {
    Vector2 coords = viewport_->unproject({static_cast<float>(screenX), static_cast<float>(screenY)});
    Actor* target = touchFocus_ ? touchFocus_ : root_.get();
    touchFocus_ = nullptr;
    InputEvent ev;
    ev.type = InputEvent::Type::touchUp;
    ev.stageX = coords.x; ev.stageY = coords.y;
    ev.pointer = pointer; ev.button = button;
    return target->fire(ev);
}

bool Stage::touchDragged(int screenX, int screenY, int pointer) {
    Vector2 coords = viewport_->unproject({static_cast<float>(screenX), static_cast<float>(screenY)});
    Actor* target = touchFocus_ ? touchFocus_ : root_.get();
    InputEvent ev;
    ev.type = InputEvent::Type::touchDragged;
    ev.stageX = coords.x; ev.stageY = coords.y;
    ev.pointer = pointer;
    return target->fire(ev);
}

bool Stage::mouseMoved(int screenX, int screenY) {
    Vector2 coords = viewport_->unproject({static_cast<float>(screenX), static_cast<float>(screenY)});
    Actor* target = hit(coords.x, coords.y, true);
    if (!target) target = root_.get();
    InputEvent ev;
    ev.type = InputEvent::Type::mouseMoved;
    ev.stageX = coords.x; ev.stageY = coords.y;
    return target->fire(ev);
}

bool Stage::scrolled(float amountX, float amountY) {
    Actor* target = scrollFocus_ ? scrollFocus_ : root_.get();
    InputEvent ev;
    ev.type = InputEvent::Type::scrolled;
    ev.scrollAmountX = amountX; ev.scrollAmountY = amountY;
    return target->fire(ev);
}

} // namespace gdx
