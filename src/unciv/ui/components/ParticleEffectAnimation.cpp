#include "unciv/ui/components/ParticleEffectAnimation.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace unciv::ui::components {

namespace {

std::mutex& particleHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ParticleEffectAnimation::RuntimeHooks& particleHooksSlot() {
    static ParticleEffectAnimation::RuntimeHooks hooks;
    return hooks;
}

std::string stripCarriageReturn(std::string line) {
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    return line;
}

std::string readTrimmedLine(std::istream& in, bool& ok) {
    std::string line;
    ok = static_cast<bool>(std::getline(in, line));
    if (!ok) {
        return {};
    }
    return gdx::str::trim(stripCarriageReturn(std::move(line)));
}

std::string parseValueAfterColon(std::string_view line) {
    const std::size_t colon = line.find(':');
    if (colon == std::string_view::npos) {
        return {};
    }
    return gdx::str::trim(line.substr(colon + 1));
}

bool parseBoolValue(std::string_view value) {
    return gdx::str::equalsIgnoreCase(value, "true");
}

float parseFloatValue(std::string_view value, float fallback = 0.0f) {
    if (const auto parsed = gdx::str::toFloatOrNull(value)) {
        return *parsed;
    }
    return fallback;
}

int parseIntValue(std::string_view value, int fallback = 0) {
    if (const auto parsed = gdx::str::toIntOrNull(value)) {
        return *parsed;
    }
    return fallback;
}

void parseRangedKey(ParticleEmitter::RangedNumericValue& target,
                    std::string_view key,
                    std::string_view value) {
    if (key == "active") {
        target.isActive = parseBoolValue(value);
    } else if (key == "lowMin") {
        target.lowMin = parseFloatValue(value);
    } else if (key == "lowMax") {
        target.lowMax = parseFloatValue(value);
    }
}

void parseScaledKey(ParticleEmitter::ScaledNumericValue& target,
                    std::string_view key,
                    std::string_view value) {
    if (key == "active" || key == "lowMin" || key == "lowMax") {
        parseRangedKey(target, key, value);
    } else if (key == "highMin") {
        target.highMin = parseFloatValue(value);
    } else if (key == "highMax") {
        target.highMax = parseFloatValue(value);
    } else if (key == "relative") {
        target.relative = parseBoolValue(value);
    } else if (key == "scalingCount") {
        const int count = std::max(0, parseIntValue(value, 1));
        target.scaling.assign(static_cast<std::size_t>(count), 1.0f);
    } else if (gdx::str::startsWith(key, "scaling")) {
        const auto idxOpt = gdx::str::toIntOrNull(key.substr(7));
        if (idxOpt && *idxOpt >= 0) {
            const auto idx = static_cast<std::size_t>(*idxOpt);
            if (idx >= target.scaling.size()) {
                target.scaling.resize(idx + 1, 1.0f);
            }
            target.scaling[idx] = parseFloatValue(value, 1.0f);
        }
    } else if (key == "timelineCount") {
        const int count = std::max(0, parseIntValue(value, 1));
        target.timeline.assign(static_cast<std::size_t>(count), 0.0f);
    } else if (gdx::str::startsWith(key, "timeline")) {
        const auto idxOpt = gdx::str::toIntOrNull(key.substr(8));
        if (idxOpt && *idxOpt >= 0) {
            const auto idx = static_cast<std::size_t>(*idxOpt);
            if (idx >= target.timeline.size()) {
                target.timeline.resize(idx + 1, 0.0f);
            }
            target.timeline[idx] = parseFloatValue(value, 0.0f);
        }
    }
}

void parseGradientKey(ParticleEmitter::GradientColorValue& target,
                      std::string_view key,
                      std::string_view value) {
    if (key == "active") {
        target.isActive = parseBoolValue(value);
    } else if (key == "colorsCount") {
        const int count = std::max(0, parseIntValue(value, 3));
        target.colors.assign(static_cast<std::size_t>(count), 1.0f);
    } else if (gdx::str::startsWith(key, "colors")) {
        const auto idxOpt = gdx::str::toIntOrNull(key.substr(6));
        if (idxOpt && *idxOpt >= 0) {
            const auto idx = static_cast<std::size_t>(*idxOpt);
            if (idx >= target.colors.size()) {
                target.colors.resize(idx + 1, 1.0f);
            }
            target.colors[idx] = parseFloatValue(value, 1.0f);
        }
    } else if (key == "timelineCount") {
        const int count = std::max(0, parseIntValue(value, 1));
        target.timeline.assign(static_cast<std::size_t>(count), 0.0f);
    } else if (gdx::str::startsWith(key, "timeline")) {
        const auto idxOpt = gdx::str::toIntOrNull(key.substr(8));
        if (idxOpt && *idxOpt >= 0) {
            const auto idx = static_cast<std::size_t>(*idxOpt);
            if (idx >= target.timeline.size()) {
                target.timeline.resize(idx + 1, 0.0f);
            }
            target.timeline[idx] = parseFloatValue(value, 0.0f);
        }
    }
}

std::string stripPathAndExtension(std::string_view imagePath) {
    std::string normalized(imagePath);
    std::replace(normalized.begin(), normalized.end(), '\\', '/');
    const std::size_t slash = normalized.find_last_of('/');
    std::string base = (slash == std::string::npos) ? normalized : normalized.substr(slash + 1);
    const std::size_t dot = base.find_last_of('.');
    if (dot != std::string::npos) {
        base.erase(dot);
    }
    return base;
}

} // namespace

// --- ParticleEmitter value types ---

float ParticleEmitter::RangedNumericValue::newLowValue() const {
    return lowMin + (lowMax - lowMin) * gdx::MathUtils::random();
}

void ParticleEmitter::RangedNumericValue::add(float delta) {
    if (isActive) {
        lowMin += delta;
        lowMax += delta;
    } else {
        isActive = true;
        lowMin = delta;
        lowMax = delta;
    }
}

void ParticleEmitter::RangedNumericValue::scale(float scaleFactor) {
    lowMin *= scaleFactor;
    lowMax *= scaleFactor;
}

float ParticleEmitter::ScaledNumericValue::newHighValue() const {
    return highMin + (highMax - highMin) * gdx::MathUtils::random();
}

float ParticleEmitter::ScaledNumericValue::getScale(float percent) const {
    if (scaling.empty() || timeline.empty()) {
        return 1.0f;
    }
    const std::size_t count = std::min(scaling.size(), timeline.size());
    std::size_t endIndex = count;
    for (std::size_t i = 1; i < count; ++i) {
        if (timeline[i] > percent) {
            endIndex = i;
            break;
        }
    }
    if (endIndex == count) {
        return scaling[count - 1];
    }
    const std::size_t startIndex = endIndex - 1;
    const float startValue = scaling[startIndex];
    const float startTime = timeline[startIndex];
    const float span = timeline[endIndex] - startTime;
    if (span <= 0.0f) {
        return startValue;
    }
    return startValue + (scaling[endIndex] - startValue) * ((percent - startTime) / span);
}

void ParticleEmitter::ScaledNumericValue::scale(float scaleFactor) {
    RangedNumericValue::scale(scaleFactor);
    highMin *= scaleFactor;
    highMax *= scaleFactor;
}

void ParticleEmitter::GradientColorValue::getColor(float percent, float outRgb[3]) const {
    if (colors.size() < 3 || timeline.empty()) {
        outRgb[0] = 1.0f;
        outRgb[1] = 1.0f;
        outRgb[2] = 1.0f;
        return;
    }
    std::size_t startIndex = 0;
    std::size_t endIndex = timeline.size();
    for (std::size_t i = 1; i < timeline.size(); ++i) {
        if (timeline[i] > percent) {
            endIndex = i;
            break;
        }
        startIndex = i;
    }
    const float startTime = timeline[startIndex];
    const std::size_t startColorIdx = std::min(startIndex * 3, colors.size() - 3);
    const float r1 = colors[startColorIdx];
    const float g1 = colors[startColorIdx + 1];
    const float b1 = colors[startColorIdx + 2];
    if (endIndex >= timeline.size() || (endIndex * 3 + 2) >= colors.size()) {
        outRgb[0] = r1;
        outRgb[1] = g1;
        outRgb[2] = b1;
        return;
    }
    const float span = timeline[endIndex] - startTime;
    const float factor = (span > 0.0f) ? ((percent - startTime) / span) : 0.0f;
    const std::size_t endColorIdx = endIndex * 3;
    outRgb[0] = r1 + (colors[endColorIdx] - r1) * factor;
    outRgb[1] = g1 + (colors[endColorIdx + 1] - g1) * factor;
    outRgb[2] = b1 + (colors[endColorIdx + 2] - b1) * factor;
}

// --- ParticleEmitter ---

ParticleEmitter::ParticleEmitter(const ParticleEmitter& other)
    : name(other.name),
      delay(other.delay),
      duration(other.duration),
      xOffsetValue(other.xOffsetValue),
      yOffsetValue(other.yOffsetValue),
      emission(other.emission),
      life(other.life),
      lifeOffset(other.lifeOffset),
      spawnWidth(other.spawnWidth),
      spawnHeight(other.spawnHeight),
      xScale(other.xScale),
      yScale(other.yScale),
      velocity(other.velocity),
      angle(other.angle),
      rotation(other.rotation),
      wind(other.wind),
      gravity(other.gravity),
      transparency(other.transparency),
      tint(other.tint),
      spawnShape(other.spawnShape),
      spawnEllipseEdges(other.spawnEllipseEdges),
      minParticleCount(other.minParticleCount),
      maxParticleCount(other.maxParticleCount),
      attached(other.attached),
      continuous(other.continuous),
      aligned(other.aligned),
      additive(other.additive),
      behind(other.behind),
      premultipliedAlpha(other.premultipliedAlpha),
      cleansUpBlendFunction(other.cleansUpBlendFunction),
      imagePaths(other.imagePaths),
      sprites(other.sprites) {
    particles_.resize(static_cast<std::size_t>(std::max(0, maxParticleCount)));
}

ParticleEmitter& ParticleEmitter::operator=(const ParticleEmitter& other) {
    if (this == &other) {
        return *this;
    }
    ParticleEmitter copy(other);
    *this = std::move(copy);
    return *this;
}

bool ParticleEmitter::load(std::istream& input) {
    bool ok = false;
    std::string line;
    // Skip any leading blank lines before emitter header
    while (true) {
        line = readTrimmedLine(input, ok);
        if (!ok) {
            return false;
        }
        if (!line.empty()) {
            break;
        }
    }

    name = line;
    imagePaths.clear();
    std::string section;

    while (true) {
        std::string rawLine;
        if (!std::getline(input, rawLine)) {
            break;
        }
        rawLine = stripCarriageReturn(std::move(rawLine));
        const std::string trimmed = gdx::str::trim(rawLine);

        if (trimmed.empty()) {
            if (section == "- Image Paths -" || section == "- Image Path -") {
                break;
            }
            continue;
        }

        if (trimmed.size() >= 4 && gdx::str::startsWith(trimmed, "- ") &&
            gdx::str::endsWith(trimmed, " -")) {
            section = trimmed;
            continue;
        }

        if (section == "- Image Paths -" || section == "- Image Path -") {
            imagePaths.push_back(trimmed);
            continue;
        }

        const std::size_t colon = trimmed.find(':');
        if (colon == std::string::npos) {
            continue;
        }
        const std::string key = gdx::str::trim(std::string_view(trimmed).substr(0, colon));
        const std::string value = parseValueAfterColon(trimmed);

        if (section == "- Delay -") {
            parseRangedKey(delay, key, value);
        } else if (section == "- Duration -") {
            parseRangedKey(duration, key, value);
            duration.isActive = true;
        } else if (section == "- Count -") {
            if (key == "min") {
                minParticleCount = std::max(0, parseIntValue(value, 0));
            } else if (key == "max") {
                maxParticleCount = std::max(0, parseIntValue(value, 4));
            }
        } else if (section == "- Emission -") {
            parseScaledKey(emission, key, value);
        } else if (section == "- Life -") {
            parseScaledKey(life, key, value);
        } else if (section == "- Life Offset -") {
            parseScaledKey(lifeOffset, key, value);
        } else if (section == "- X Offset -") {
            parseRangedKey(xOffsetValue, key, value);
        } else if (section == "- Y Offset -") {
            parseRangedKey(yOffsetValue, key, value);
        } else if (section == "- Spawn Shape -") {
            if (key == "shape") {
                if (value == "line") {
                    spawnShape = SpawnShape::line;
                } else if (value == "square") {
                    spawnShape = SpawnShape::square;
                } else if (value == "ellipse") {
                    spawnShape = SpawnShape::ellipse;
                } else {
                    spawnShape = SpawnShape::point;
                }
            } else if (key == "edges") {
                spawnEllipseEdges = parseBoolValue(value);
            }
        } else if (section == "- Spawn Width -") {
            parseScaledKey(spawnWidth, key, value);
        } else if (section == "- Spawn Height -") {
            parseScaledKey(spawnHeight, key, value);
        } else if (section == "- X Scale -" || section == "- Scale -") {
            parseScaledKey(xScale, key, value);
        } else if (section == "- Y Scale -") {
            parseScaledKey(yScale, key, value);
        } else if (section == "- Velocity -") {
            parseScaledKey(velocity, key, value);
        } else if (section == "- Angle -") {
            parseScaledKey(angle, key, value);
        } else if (section == "- Rotation -") {
            parseScaledKey(rotation, key, value);
        } else if (section == "- Wind -") {
            parseScaledKey(wind, key, value);
        } else if (section == "- Gravity -") {
            parseScaledKey(gravity, key, value);
        } else if (section == "- Tint -") {
            parseGradientKey(tint, key, value);
        } else if (section == "- Transparency -") {
            parseScaledKey(transparency, key, value);
        } else if (section == "- Options -") {
            if (key == "attached") {
                attached = parseBoolValue(value);
            } else if (key == "continuous") {
                continuous = parseBoolValue(value);
            } else if (key == "aligned") {
                aligned = parseBoolValue(value);
            } else if (key == "additive") {
                additive = parseBoolValue(value);
            } else if (key == "behind") {
                behind = parseBoolValue(value);
            } else if (key == "premultipliedAlpha") {
                premultipliedAlpha = parseBoolValue(value);
            }
        }
    }

    particles_.resize(static_cast<std::size_t>(std::max(0, maxParticleCount)));
    return true;
}

void ParticleEmitter::loadSprites(const gdx::TextureAtlas& atlas) {
    sprites.clear();
    for (const std::string& path : imagePaths) {
        std::string regionName = stripPathAndExtension(path);
        auto region = atlas.findRegion(regionName);
        if (!region) {
            std::string normalized = path;
            std::replace(normalized.begin(), normalized.end(), '\\', '/');
            const std::size_t dot = normalized.find_last_of('.');
            if (dot != std::string::npos) {
                normalized.erase(dot);
            }
            region = atlas.findRegion(normalized);
        }
        if (region) {
            sprites.push_back(*region);
        }
    }
}

void ParticleEmitter::start() {
    firstUpdate_ = true;
    allowCompletion_ = false;
    restart();
}

void ParticleEmitter::reset() {
    emissionDelta_ = 0.0f;
    durationTimer_ = durationValue_;
    for (auto& particle : particles_) {
        particle.active = false;
    }
    activeCount_ = 0;
    start();
}

void ParticleEmitter::allowCompletion() {
    allowCompletion_ = true;
    durationTimer_ = durationValue_;
}

void ParticleEmitter::restart() {
    delayValue_ = delay.isActive ? delay.newLowValue() : 0.0f;
    delayTimer_ = 0.0f;

    durationTimer_ -= durationValue_;
    if (durationTimer_ < 0.0f) {
        durationTimer_ = 0.0f;
    }
    durationValue_ = duration.newLowValue();

    emissionValue_ = emission.newLowValue();
    emissionDiff_ = emission.newHighValue();
    if (!emission.relative) {
        emissionDiff_ -= emissionValue_;
    }

    lifeValue_ = life.newLowValue();
    lifeDiff_ = life.newHighValue();
    if (!life.relative) {
        lifeDiff_ -= lifeValue_;
    }

    lifeOffsetValue_ = lifeOffset.isActive ? lifeOffset.newLowValue() : 0.0f;
    lifeOffsetDiff_ = lifeOffset.newHighValue();
    if (!lifeOffset.relative) {
        lifeOffsetDiff_ -= lifeOffsetValue_;
    }

    spawnWidthValue_ = spawnWidth.newLowValue();
    spawnWidthDiff_ = spawnWidth.newHighValue();
    if (!spawnWidth.relative) {
        spawnWidthDiff_ -= spawnWidthValue_;
    }

    spawnHeightValue_ = spawnHeight.newLowValue();
    spawnHeightDiff_ = spawnHeight.newHighValue();
    if (!spawnHeight.relative) {
        spawnHeightDiff_ -= spawnHeightValue_;
    }
}

void ParticleEmitter::setPosition(float x, float y) {
    if (attached) {
        const float dx = x - x_;
        const float dy = y - y_;
        for (auto& p : particles_) {
            if (p.active) {
                p.x += dx;
                p.y += dy;
            }
        }
    }
    x_ = x;
    y_ = y;
}

void ParticleEmitter::scaleSize(float scaleFactor) {
    if (scaleFactor == 1.0f) {
        return;
    }
    xScale.scale(scaleFactor);
    yScale.scale(scaleFactor);
    spawnWidth.scale(scaleFactor);
    spawnHeight.scale(scaleFactor);
    xOffsetValue.scale(scaleFactor);
    yOffsetValue.scale(scaleFactor);
}

void ParticleEmitter::scaleMotion(float scaleFactor) {
    if (scaleFactor == 1.0f) {
        return;
    }
    velocity.scale(scaleFactor);
    wind.scale(scaleFactor);
    gravity.scale(scaleFactor);
}

void ParticleEmitter::addParticle() {
    if (activeCount_ >= maxParticleCount || particles_.empty()) {
        return;
    }
    for (std::size_t i = 0; i < particles_.size(); ++i) {
        if (!particles_[i].active) {
            activateParticle(i);
            particles_[i].active = true;
            ++activeCount_;
            return;
        }
    }
}

void ParticleEmitter::activateParticle(std::size_t index) {
    Particle& p = particles_[index];
    const float percent =
        (durationValue_ > 0.0f) ? gdx::MathUtils::clamp(durationTimer_ / durationValue_, 0.0f, 1.0f) : 1.0f;

    p.life = std::max(1.0f, lifeValue_ + lifeDiff_ * life.getScale(percent));
    p.currentLife = p.life;

    if (velocity.isActive) {
        p.velocity = velocity.newLowValue();
        p.velocityDiff = velocity.newHighValue();
        if (!velocity.relative) {
            p.velocityDiff -= p.velocity;
        }
    } else {
        p.velocity = 0.0f;
        p.velocityDiff = 0.0f;
    }

    p.angle = angle.newLowValue();
    p.angleDiff = angle.newHighValue();
    if (!angle.relative) {
        p.angleDiff -= p.angle;
    }
    const float initialAngleRad =
        (p.angle + p.angleDiff * angle.getScale(0.0f)) * gdx::MathUtils::degreesToRadians;
    p.angleCos = std::cos(initialAngleRad);
    p.angleSin = std::sin(initialAngleRad);

    p.scaleX = xScale.newLowValue();
    p.scaleXDiff = xScale.newHighValue();
    if (!xScale.relative) {
        p.scaleXDiff -= p.scaleX;
    }

    if (yScale.isActive) {
        p.scaleY = yScale.newLowValue();
        p.scaleYDiff = yScale.newHighValue();
        if (!yScale.relative) {
            p.scaleYDiff -= p.scaleY;
        }
    } else {
        p.scaleY = p.scaleX;
        p.scaleYDiff = p.scaleXDiff;
    }

    if (rotation.isActive) {
        p.rotation = rotation.newLowValue();
        p.rotationDiff = rotation.newHighValue();
        if (!rotation.relative) {
            p.rotationDiff -= p.rotation;
        }
    } else {
        p.rotation = 0.0f;
        p.rotationDiff = 0.0f;
    }

    if (wind.isActive) {
        p.wind = wind.newLowValue();
        p.windDiff = wind.newHighValue();
        if (!wind.relative) {
            p.windDiff -= p.wind;
        }
    } else {
        p.wind = 0.0f;
        p.windDiff = 0.0f;
    }

    if (gravity.isActive) {
        p.gravity = gravity.newLowValue();
        p.gravityDiff = gravity.newHighValue();
        if (!gravity.relative) {
            p.gravityDiff -= p.gravity;
        }
    } else {
        p.gravity = 0.0f;
        p.gravityDiff = 0.0f;
    }

    p.transparency = transparency.newLowValue();
    p.transparencyDiff = transparency.newHighValue() - p.transparency;

    float px = x_;
    float py = y_;
    if (xOffsetValue.isActive) {
        px += xOffsetValue.newLowValue();
    }
    if (yOffsetValue.isActive) {
        py += yOffsetValue.newLowValue();
    }

    const float sw = spawnWidthValue_ + spawnWidthDiff_ * spawnWidth.getScale(percent);
    const float sh = spawnHeightValue_ + spawnHeightDiff_ * spawnHeight.getScale(percent);
    switch (spawnShape) {
        case SpawnShape::square:
            px += gdx::MathUtils::random(sw) - sw * 0.5f;
            py += gdx::MathUtils::random(sh) - sh * 0.5f;
            break;
        case SpawnShape::ellipse: {
            const float radiusX = sw * 0.5f;
            const float radiusY = sh * 0.5f;
            if (radiusX != 0.0f && radiusY != 0.0f) {
                const float theta = gdx::MathUtils::random(0.0f, gdx::MathUtils::PI2);
                const float r = spawnEllipseEdges ? 1.0f : std::sqrt(gdx::MathUtils::random());
                px += std::cos(theta) * radiusX * r;
                py += std::sin(theta) * radiusY * r;
            }
            break;
        }
        case SpawnShape::line: {
            const float t = gdx::MathUtils::random();
            px += t * sw - sw * 0.5f;
            py += t * sh - sh * 0.5f;
            break;
        }
        case SpawnShape::point:
        default:
            break;
    }
    p.x = px;
    p.y = py;

    if (!sprites.empty()) {
        p.spriteIndex = static_cast<std::size_t>(
            gdx::Random::Default().nextInt(static_cast<std::int32_t>(sprites.size())));
    } else {
        p.spriteIndex = 0;
    }

    if (lifeOffset.isActive) {
        const float offsetMillis = lifeOffsetValue_ + lifeOffsetDiff_ * lifeOffset.getScale(percent);
        if (offsetMillis > 0.0f) {
            const float clampedOffset = std::min(offsetMillis, p.currentLife);
            updateParticle(p, clampedOffset / 1000.0f, clampedOffset);
        }
    }
}

bool ParticleEmitter::updateParticle(Particle& p, float delta, float deltaMillis) {
    p.currentLife -= deltaMillis;
    if (p.currentLife <= 0.0f) {
        return false;
    }
    const float percent = 1.0f - (p.currentLife / p.life);

    if (velocity.isActive) {
        const float vel = (p.velocity + p.velocityDiff * velocity.getScale(percent)) * delta;
        if (angle.isActive) {
            const float angRad =
                (p.angle + p.angleDiff * angle.getScale(percent)) * gdx::MathUtils::degreesToRadians;
            p.angleCos = std::cos(angRad);
            p.angleSin = std::sin(angRad);
        }
        p.x += vel * p.angleCos;
        p.y += vel * p.angleSin;
    }
    if (wind.isActive) {
        p.x += (p.wind + p.windDiff * wind.getScale(percent)) * delta;
    }
    if (gravity.isActive) {
        p.y += (p.gravity + p.gravityDiff * gravity.getScale(percent)) * delta;
    }
    return true;
}

void ParticleEmitter::update(float delta) {
    accumulator_ += delta * 1000.0f;
    if (accumulator_ < 1.0f) {
        return;
    }
    const float deltaMillis = std::floor(accumulator_);
    accumulator_ -= deltaMillis;
    const float stepSeconds = deltaMillis / 1000.0f;

    if (delayTimer_ < delayValue_) {
        delayTimer_ += deltaMillis;
    } else {
        bool done = false;
        if (firstUpdate_) {
            firstUpdate_ = false;
            if (minParticleCount > 0) {
                addParticle();
            }
        }

        if (durationTimer_ < durationValue_) {
            durationTimer_ += deltaMillis;
        } else {
            if (!continuous || allowCompletion_) {
                done = true;
            } else {
                restart();
            }
        }

        if (!done) {
            emissionDelta_ += deltaMillis;
            const float percent = (durationValue_ > 0.0f)
                                      ? gdx::MathUtils::clamp(durationTimer_ / durationValue_, 0.0f, 1.0f)
                                      : 1.0f;
            float emissionTime = emissionValue_ + emissionDiff_ * emission.getScale(percent);
            if (emissionTime > 0.0f) {
                emissionTime = 1000.0f / emissionTime;
                if (emissionDelta_ >= emissionTime) {
                    int emitCount = static_cast<int>(emissionDelta_ / emissionTime);
                    emitCount = std::min(emitCount, maxParticleCount - activeCount_);
                    emissionDelta_ -= static_cast<float>(emitCount) * emissionTime;
                    emissionDelta_ = std::fmod(emissionDelta_, emissionTime);
                    for (int i = 0; i < emitCount; ++i) {
                        addParticle();
                    }
                }
            }
            if (activeCount_ < minParticleCount) {
                const int needed = minParticleCount - activeCount_;
                for (int i = 0; i < needed; ++i) {
                    addParticle();
                }
            }
        }
    }

    for (auto& p : particles_) {
        if (!p.active) {
            continue;
        }
        if (!updateParticle(p, stepSeconds, deltaMillis)) {
            p.active = false;
            --activeCount_;
        }
    }
}

void ParticleEmitter::draw(gdx::SpriteBatch& batch, float delta) {
    update(delta);
    if (activeCount_ <= 0) {
        return;
    }

    const gdx::Color prevColor = batch.getColor();
    for (const auto& p : particles_) {
        if (!p.active) {
            continue;
        }
        const float percent = gdx::MathUtils::clamp(1.0f - (p.currentLife / p.life), 0.0f, 1.0f);
        float rgb[3] = {1.0f, 1.0f, 1.0f};
        tint.getColor(percent, rgb);
        const float alpha = gdx::MathUtils::clamp(
            p.transparency + p.transparencyDiff * transparency.getScale(percent), 0.0f, 1.0f);
        batch.setColor(rgb[0], rgb[1], rgb[2], alpha);

        const float width = std::max(0.0f, p.scaleX + p.scaleXDiff * xScale.getScale(percent));
        const float height = yScale.isActive
                                 ? std::max(0.0f, p.scaleY + p.scaleYDiff * yScale.getScale(percent))
                                 : width;
        float rot = rotation.isActive
                        ? (p.rotation + p.rotationDiff * rotation.getScale(percent))
                        : 0.0f;
        if (aligned) {
            rot += p.angle;
        }

        if (!sprites.empty()) {
            const gdx::TextureRegion& region = sprites[p.spriteIndex % sprites.size()];
            batch.draw(region,
                       p.x - width * 0.5f,
                       p.y - height * 0.5f,
                       width,
                       height,
                       width * 0.5f,
                       height * 0.5f,
                       1.0f,
                       1.0f,
                       rot);
        } else {
            batch.drawRect(p.x - width * 0.5f,
                           p.y - height * 0.5f,
                           width,
                           height,
                           gdx::Color(rgb[0], rgb[1], rgb[2], alpha));
        }
    }
    batch.setColor(prevColor);
}

bool ParticleEmitter::isComplete() const noexcept {
    if (continuous && !allowCompletion_) {
        return false;
    }
    if (delayTimer_ < delayValue_) {
        return false;
    }
    return durationTimer_ >= durationValue_ && activeCount_ == 0;
}

void ParticleEmitter::dispose() {
    particles_.clear();
    sprites.clear();
    activeCount_ = 0;
}

// --- ParticleEffect ---

ParticleEffect::ParticleEffect(const ParticleEffect& other) {
    emitters.reserve(other.emitters.size());
    for (const auto& emitter : other.emitters) {
        emitters.emplace_back(emitter);
    }
}

ParticleEffect& ParticleEffect::operator=(const ParticleEffect& other) {
    if (this == &other) {
        return *this;
    }
    ParticleEffect copy(other);
    *this = std::move(copy);
    return *this;
}

void ParticleEffect::load(const gdx::FileHandle& effectFile, const gdx::TextureAtlas& atlas) {
    loadEmitters(effectFile);
    loadEmitterImages(atlas);
}

void ParticleEffect::loadEmitters(const gdx::FileHandle& effectFile) {
    emitters.clear();
    if (!effectFile.exists()) {
        return;
    }
    std::istringstream stream(effectFile.readString());
    while (stream.good()) {
        ParticleEmitter emitter;
        if (!emitter.load(stream)) {
            break;
        }
        emitters.push_back(std::move(emitter));
    }
}

void ParticleEffect::loadEmitterImages(const gdx::TextureAtlas& atlas) {
    for (auto& emitter : emitters) {
        emitter.loadSprites(atlas);
    }
}

void ParticleEffect::setEmittersCleanUpBlendFunction(bool cleanUpBlendFunction) {
    for (auto& emitter : emitters) {
        emitter.setCleansUpBlendFunction(cleanUpBlendFunction);
    }
}

void ParticleEffect::scaleEffect(float scaleFactor) {
    for (auto& emitter : emitters) {
        emitter.scaleSize(scaleFactor);
        emitter.scaleMotion(scaleFactor);
    }
}

void ParticleEffect::start() {
    for (auto& emitter : emitters) {
        emitter.start();
    }
}

void ParticleEffect::reset() {
    for (auto& emitter : emitters) {
        emitter.reset();
    }
}

void ParticleEffect::setPosition(float x, float y) {
    for (auto& emitter : emitters) {
        emitter.setPosition(x, y);
    }
}

void ParticleEffect::update(float delta) {
    for (auto& emitter : emitters) {
        emitter.update(delta);
    }
}

void ParticleEffect::draw(gdx::SpriteBatch& batch, float delta) {
    for (auto& emitter : emitters) {
        emitter.draw(batch, delta);
    }
}

bool ParticleEffect::isComplete() const noexcept {
    for (const auto& emitter : emitters) {
        if (!emitter.isComplete()) {
            return false;
        }
    }
    return true;
}

void ParticleEffect::dispose() {
    for (auto& emitter : emitters) {
        emitter.dispose();
    }
    emitters.clear();
}

// --- ParticleEffectAnimation ---

const gdx::Vector2 ParticleEffectAnimation::halfPoint{0.5f, 0.5f};

std::shared_ptr<gdx::TextureAtlas> ParticleEffectAnimation::resolveAtlas(
    const std::string& atlasName) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getSpecificAtlas) {
        return hooks.getSpecificAtlas(atlasName);
    }
    return images::ImageGetter::getSpecificAtlas(atlasName);
}

bool ParticleEffectAnimation::isEnabled(const UncivGame& game, const std::string& atlasName) {
    return game.settings.continuousRendering && resolveAtlas(atlasName) != nullptr;
}

void ParticleEffectAnimation::ParticleEffectData::update(float delta) {
    accumulatedTime_ += delta;
    float rawPercent = 1.0f;
    if (travelTime > 0.0f) {
        rawPercent = (accumulatedTime_ - delay) / travelTime;
    } else if (accumulatedTime_ < delay) {
        rawPercent = 0.0f;
    }
    percent_ = interpolation.apply(gdx::MathUtils::clamp(rawPercent, 0.0f, 1.0f));
}

void ParticleEffectAnimation::load(const std::string& effectsFile,
                                   const std::string& atlasName,
                                   int count) {
    activeEffectData_.clear();
    const auto atlas = resolveAtlas(atlasName);
    if (!atlas) {
        throw std::runtime_error("ParticleEffectAnimation atlas not found: " + atlasName);
    }
    templateEffect_.load(gdx::Gdx::files().internal(effectsFile), *atlas);
    templateEffect_.setEmittersCleanUpBlendFunction(false);

    maxDuration_ = 0.0f;
    bool hasDuration = false;
    for (const auto& emitter : templateEffect_.emitters) {
        const float emitterTotal =
            emitter.getDuration().lowMax + (emitter.delay.isActive ? emitter.delay.lowMax : 0.0f);
        if (!hasDuration || emitterTotal > maxDuration_) {
            maxDuration_ = emitterTotal;
            hasDuration = true;
        }
    }

    for (int i = 0; i < count; ++i) {
        newEffect(i);
    }
}

void ParticleEffectAnimation::newEffect(int dummy) {
    (void)dummy;
    ParticleEffect effect(templateEffect_);
    ParticleEffectData data(nextIndex_, std::move(effect), maxDuration_ / 1000.0f);
    ++nextIndex_;
    configure(data);
    if (data.delay > 0.0f) {
        for (auto& emitter : data.effect.emitters) {
            emitter.delay.add(data.delay * 1000.0f);
        }
    }
    if (lastScale_ != 1.0f) {
        data.effect.scaleEffect(lastScale_);
    }
    data.effect.start();
    activeEffectData_.push_back(std::move(data));
}

void ParticleEffectAnimation::dispose() {
    std::vector<ParticleEffectData> effects = std::move(activeEffectData_);
    activeEffectData_.clear();
    for (auto& effectData : effects) {
        effectData.effect.dispose();
    }
    templateEffect_.dispose();
}

void ParticleEffectAnimation::render(gdx::Stage* stage, float delta) {
    if (maxDuration_ == 0.0f || stage == nullptr) {
        return;
    }

    const RuntimeHooks hooks = getRuntimeHooks();
    gdx::SpriteBatch* effectsBatch =
        hooks.getStageBatch ? hooks.getStageBatch(*stage) : &effectsBatch_;
    if (effectsBatch == nullptr) {
        return;
    }

    getTargetBounds(targetBounds_);
    const float newScale = getScale();
    if (newScale > 0.0f && newScale != lastScale_ && lastScale_ != 0.0f) {
        const float scaleChange = newScale / lastScale_;
        lastScale_ = newScale;
        for (auto& effectData : activeEffectData_) {
            effectData.effect.scaleEffect(scaleChange);
        }
    }

    int repeatCount = 0;

    effectsBatch->begin();
    for (auto it = activeEffectData_.begin(); it != activeEffectData_.end();) {
        ParticleEffectData& effectData = *it;
        effectData.update(delta);
        const float x = targetBounds_.x + targetBounds_.width * effectData.currentX();
        const float y = targetBounds_.y + targetBounds_.height * effectData.currentY();
        effectData.effect.setPosition(x, y);
        effectData.effect.draw(*effectsBatch, delta);
        if (effectData.effect.isComplete()) {
            repeatCount += onComplete(effectData);
            effectData.effect.dispose();
            it = activeEffectData_.erase(it);
        } else {
            ++it;
        }
    }
    effectsBatch->setColor(gdx::Color::WHITE);
    effectsBatch->end();

    for (int i = 0; i < repeatCount; ++i) {
        newEffect(i);
    }
}

void ParticleEffectAnimation::removeEmitters(
    ParticleEffect& effect,
    const std::function<bool(const std::string&)>& predicate) {
    if (!predicate) {
        return;
    }
    effect.emitters.erase(
        std::remove_if(effect.emitters.begin(),
                       effect.emitters.end(),
                       [&predicate](const ParticleEmitter& emitter) {
                           return predicate(emitter.name);
                       }),
        effect.emitters.end());
}

void ParticleEffectAnimation::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(particleHooksMutex());
    particleHooksSlot() = std::move(hooks);
}

ParticleEffectAnimation::RuntimeHooks ParticleEffectAnimation::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(particleHooksMutex());
    return particleHooksSlot();
}

void ParticleEffectAnimation::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(particleHooksMutex());
    particleHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::components
