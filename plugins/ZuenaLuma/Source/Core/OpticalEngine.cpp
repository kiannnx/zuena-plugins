#include "OpticalEngine.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace luma
{
namespace
{
constexpr double pi = std::numbers::pi;
double linear(double dB) noexcept
{
    return std::exp(dB * (std::numbers::ln10 / 20.0));
}
double db(double amplitude) noexcept
{
    return 20.0 * std::log10(std::max(amplitude, 1.0e-9));
}
double signal(double x) noexcept
{
    // Keep squared detector levels and filtered peaks finite even with malformed double input.
    return std::isfinite(x) ? std::clamp(x, -1.0e100, 1.0e100) : 0.0;
}
double control(double value, double low, double high, double fallback) noexcept
{
    return std::isfinite(value) ? std::clamp(value, low, high) : fallback;
}
double classicKnee(double over) noexcept
{
    constexpr double half = 3.0;
    if (over <= -half)
        return 0.0;
    if (over >= half)
        return over;
    return (over + half) * (over + half) / (4.0 * half);
}
OversamplingFactor validFactor(OversamplingFactor f) noexcept
{
    return f == OversamplingFactor::two || f == OversamplingFactor::four ? f : OversamplingFactor::off;
}
Character validCharacter(Character c) noexcept
{
    return characterIndex(c) < characterCount ? c : Character::optical;
}
double ratioFor(const Controls &c, const CharacterSpec &spec) noexcept
{
    return c.limit ? spec.limitRatio : control(c.ratio, 1.0, 20.0, 3.0);
}
constexpr double autoMemoryShare = 0.6;  // Auto release: the slow memory holds 60 % of a long reduction
constexpr double autoMemoryCharge = 0.5; // seconds
constexpr double switchFadeSeconds = 0.004;
} // namespace

void OpticalEngine::prepare(double sampleRate, const Controls &controls)
{
    rate = std::isfinite(sampleRate) ? std::clamp(sampleRate, 8000.0, 768000.0) : 48000.0;
    smoothing = math::sampleWeight(rate, 0.008);
    detectorSpeed = math::sampleWeight(rate, 0.002);
    preciseWeights = math::PowerWeights::at(rate, 0.006);
    vcaWeights = math::PowerWeights::at(rate, 0.001);
    charge = math::sampleWeight(rate, 0.48);
    autoCharge = math::sampleWeight(rate, autoMemoryCharge);
    dcCoefficient = -std::expm1(-2.0 * pi * 10.0 / rate);
    presenceSpeed = -std::expm1(-2.0 * pi * 3500.0 / rate);
    peakDecay = std::exp(-1.0 / (rate * 0.72));
    // Exact sampled damped movement. 1.25% overshoot and first arrival at 99% in 300 ms.
    const double logOvershoot = -std::log(0.0125);
    const double damping = logOvershoot / std::hypot(pi, logOvershoot);
    const double k = std::sqrt(1.0 - damping * damping);
    const auto response = [k, damping](double t)
    { return 1.0 - std::exp(-damping * t) * (std::cos(k * t) + damping * std::sin(k * t) / k); };
    double lo = 0.0, hi = pi / k;
    for (int i = 0; i < 36; ++i)
    {
        const double mid = (lo + hi) * 0.5;
        if (response(mid) < 0.99)
            lo = mid;
        else
            hi = mid;
    }
    const double omega = (lo + hi) / 0.60;
    const double angle = omega * k / rate;
    const double decay = std::exp(-damping * omega / rate);
    a11 = decay * (std::cos(angle) + damping * std::sin(angle) / k);
    a12 = decay * std::sin(angle) / (omega * k);
    a21 = -omega * omega * a12;
    a22 = decay * (std::cos(angle) - damping * std::sin(angle) / k);
    // Delay lines: the longest lookahead plus the 4x oversampling latency. Only here is memory reserved.
    delaySize = static_cast<std::size_t>(std::ceil(maxLookaheadMs * 0.001 * rate))
                + static_cast<std::size_t>(Oversampler::latency(OversamplingFactor::four)) + 2;
    for (auto &ch : channel)
    {
        ch.audio.assign(delaySize, 0.0);
        ch.gain.assign(delaySize, 1.0);
    }
    haveControls = false;
    setControls(controls);
    clear();
}

void OpticalEngine::clear() noexcept
{
    linked = {};
    individual = {};
    inputFilter = {};
    keyFilter = {};
    inputMeter = {};
    outputMeter = {};
    dynamic = {};
    vcaPower = {};
    reductionLeft = reductionRight = inputPeak = outputPeak = 0;
    current = target;
    for (std::size_t c = 1; c < characterCount; ++c)
        running[c] = target.weight[c] > 0.0;
    for (auto &ch : channel)
    {
        std::fill(ch.audio.begin(), ch.audio.end(), 0.0);
        std::fill(ch.gain.begin(), ch.gain.end(), 1.0);
        ch.colourDc = 0.0;
    }
    writeIndex = 0;
    applyLatency();
    switchGain = 1.0;
    switchStep = 0.0;
}

void OpticalEngine::applyLatency() noexcept
{
    lookaheadSamples = wantedLookahead;
    factor = wantedFactor;
    for (auto &ch : channel)
        ch.oversampler.clear();
    activeLatency.store(lookaheadSamples + Oversampler::latency(factor), std::memory_order_relaxed);
}

void OpticalEngine::setControls(const Controls &c) noexcept
{
    if (haveControls && c == previousControls)
        return;
    previousControls = c;
    haveControls = true;
    const double recovery = control(c.recoveryPercent, 50.0, 200.0, 100.0) / 100.0;
    const double highpassHz = control(c.highpassHz, 0.0, 300.0, 0.0);
    const double ratio = control(c.ratio, 1.0, 20.0, 3.0);
    target.depth = control(c.reduction, 0.0, 100.0, 48.0);
    target.makeup = linear(control(c.makeupDb, -18.0, 24.0, 0.0) + (c.autoMakeup ? referenceReductionDb(c) : 0.0));
    target.highpass = -std::expm1(-2.0 * pi * std::max(10.0, highpassHz) / rate);
    target.highpassMix = std::min(highpassHz / 10.0, 1.0);
    target.emphasis = linear(control(c.emphasisDb, 0.0, 9.0, 0.0)) - 1.0;
    target.preciseHighpass = math::integratorCoefficient(math::warpedFrequency(std::max(1.0, highpassHz), rate));
    target.preciseShelf = math::integratorCoefficient(math::warpedFrequency(3500.0, rate)
                                                      * std::sqrt(1.0 + target.emphasis));
    target.cutoffMix = std::min(highpassHz, 1.0);
    target.fastRelease = math::sampleWeight(rate, 0.080 * recovery);
    target.slowRelease = math::sampleWeight(rate, 1.15 * recovery);
    target.mix = c.bypass ? 0.0 : control(c.mixPercent, 0.0, 100.0, 100.0) / 100.0;
    // (ratio - 1) / ratio is exactly 2/3 at the 0.4.0 default of 3:1.
    target.slope = c.limit ? 11.0 / 12.0 : (ratio - 1.0) / ratio;
    target.keyMix = c.external ? 1.0 : 0.0;
    target.attack = math::sampleWeight(rate, 0.001 * control(c.attackMs, 1.0, 40.0, 8.0));
    target.link = control(c.stereoLinkPercent, 0.0, 100.0, 100.0) / 100.0;
    target.range = control(c.rangeDb, 0.0, 40.0, 40.0);
    target.audition = c.audition && !c.bypass ? 1.0 : 0.0;
    target.precision = c.precision ? 1.0 : 0.0;
    const auto chosen = characterIndex(validCharacter(c.character));
    for (std::size_t i = 0; i < characterCount; ++i)
    {
        target.weight[i] = i == chosen ? 1.0 : 0.0;
        const auto &spec = characters[i];
        const double r = ratioFor(c, spec);
        target.kOf[i] = spec.feedback ? r - 1.0 : 1.0 - 1.0 / r;
        const double release = mapReleaseS(spec, c.recoveryPercent);
        target.attackOf[i] = math::sampleWeight(rate, 0.001 * mapAttackMs(spec, c.attackMs));
        target.releaseOf[i] = math::sampleWeight(rate, release);
        target.memoryOf[i] = math::sampleWeight(rate, 2.5 * release);
    }
    target.colour = control(c.colourPercent, 0.0, 100.0, 0.0) / 100.0;
    target.allButtons = c.limit && validCharacter(c.character) == Character::fet ? 1.0 : 0.0;
    target.autoRelease = c.autoRelease ? 1.0 : 0.0;
    wantedLookahead = static_cast<int>(std::lround(control(c.lookaheadMs, 0.0, maxLookaheadMs, 0.0) * 0.001 * rate));
    wantedFactor = validFactor(c.oversampling);
}

void OpticalEngine::updateNeedle(Needle &m, double amp) const noexcept
{
    const double offset = m.level - amp;
    const double speed = a21 * offset + a22 * m.speed;
    m.level = amp + a11 * offset + a12 * m.speed;
    m.speed = speed;
}

OpticalEngine::DetectorSample OpticalEngine::detect(DetectorFilter &f, double x) const noexcept
{
    f.low += current.highpass * (x - f.low);
    const double hp = x - current.highpassMix * f.low;
    f.presence += presenceSpeed * (hp - f.presence);
    const auto lowpass = [](double sample, double coefficient, double &integrator)
    {
        const double delta = coefficient * (sample - integrator);
        const double low = integrator + delta;
        integrator = low + delta;
        return low;
    };
    const double preciseHp = x - current.cutoffMix * lowpass(x, current.preciseHighpass, f.highpassIntegrator);
    const double preciseLow = lowpass(preciseHp, current.preciseShelf, f.shelfIntegrator);
    return {hp + current.emphasis * (hp - f.presence),
            preciseHp + current.emphasis * (preciseHp - preciseLow)};
}

double OpticalEngine::compress(Cell &cell, double precisePower, double threshold, double slope) const noexcept
{
    // Calibration is expressed as the peak of a sine at the detector.
    const double power = std::lerp(cell.power, precisePower, current.precision);
    const double over = 10.0 * std::log10(std::max(2.0 * power, 1.0e-15)) - threshold;
    const double knee = std::lerp(classicKnee(over), math::precisionKnee(over), current.precision);
    const double demand = std::min(40.0, knee * slope);
    // Precision: the cell answers large jumps faster (program-dependent attack). Classic keeps the fixed attack.
    const double rise = demand - cell.fast;
    const double attack = math::programAttackWeight(current.attack, rise, current.precision);
    cell.fast += (rise > 0.0 ? attack : current.fastRelease) * rise;
    cell.memory += (demand > cell.memory ? charge : current.slowRelease) * (demand - cell.memory);
    const double depth = std::max(cell.fast, 0.52 * cell.memory);
    return depth < 1.0e-9 ? 0.0 : depth;
}

double OpticalEngine::colourDifference(double audio, double gain, double reductionDb) const noexcept
{
    const double u = audio / colourReference;
    double sum = 0.0;
    for (std::size_t c = 0; c < characterCount; ++c)
    {
        const double weight = current.weight[c];
        if (weight <= 0.0)
            continue;
        const auto &spec = characters[c];
        double amount = current.colour * (spec.k0 + spec.k1 * reductionDb);
        if (c == characterIndex(Character::fet))
            amount *= std::lerp(1.0, allButtonsColour, current.allButtons);
        sum += weight * amount * (shape(u, spec.drive, spec.bias) - u);
    }
    return sum * gain * colourReference;
}

template <typename Sample>
void OpticalEngine::processSamples(std::span<Sample> left, std::span<Sample> right, std::span<const Sample> keyLeft,
                                   std::span<const Sample> keyRight) noexcept
{
    const bool stereo = !right.empty();
    const auto samples = stereo ? std::min(left.size(), right.size()) : left.size();
    const bool hasKey = keyLeft.size() >= samples && !keyLeft.empty();
    const bool stereoKey = hasKey && keyRight.size() >= samples;
    const auto follow = [this](double &x, double goal)
    {
        x += smoothing * (goal - x);
        if (std::abs(goal - x) < 1.0e-12)
            x = goal;
    };
    for (std::size_t i = 0; i < samples; ++i)
    {
        follow(current.depth, target.depth);
        follow(current.makeup, target.makeup);
        follow(current.highpass, target.highpass);
        follow(current.highpassMix, target.highpassMix);
        follow(current.emphasis, target.emphasis);
        follow(current.mix, target.mix);
        follow(current.slope, target.slope);
        follow(current.keyMix, hasKey ? target.keyMix : 0.0);
        follow(current.fastRelease, target.fastRelease);
        follow(current.slowRelease, target.slowRelease);
        follow(current.attack, target.attack);
        follow(current.link, target.link);
        follow(current.range, target.range);
        follow(current.audition, target.audition);
        follow(current.precision, target.precision);
        follow(current.preciseHighpass, target.preciseHighpass);
        follow(current.preciseShelf, target.preciseShelf);
        follow(current.cutoffMix, target.cutoffMix);
        bool anyNew = false;
        follow(current.weight[0], target.weight[0]);
        for (std::size_t c = 1; c < characterCount; ++c)
        {
            follow(current.weight[c], target.weight[c]);
            const bool wanted = current.weight[c] > 0.0 || target.weight[c] > 0.0;
            if (wanted)
            {
                follow(current.attackOf[c], target.attackOf[c]);
                follow(current.releaseOf[c], target.releaseOf[c]);
                follow(current.memoryOf[c], target.memoryOf[c]);
                follow(current.kOf[c], target.kOf[c]);
                if (!running[c])
                {
                    // Start from the reduction in effect, so switching character never jumps in gain.
                    const double both = std::max(reductionLeft, reductionRight);
                    dynamic[c - 1] = {{{both, both}, {reductionLeft, reductionLeft}, {reductionRight, reductionRight}}};
                }
            }
            running[c] = wanted;
            anyNew = anyNew || wanted;
        }
        follow(current.colour, target.colour);
        follow(current.allButtons, target.allButtons);
        follow(current.autoRelease, target.autoRelease);

        const double l = signal(left[i]), r = stereo ? signal(right[i]) : l;
        const auto il = detect(inputFilter[0], l);
        const auto ir = stereo ? detect(inputFilter[1], r) : il;
        const auto el = hasKey ? detect(keyFilter[0], signal(keyLeft[i])) : il;
        const auto er = stereoKey ? detect(keyFilter[1], signal(keyRight[i])) : (hasKey ? el : ir);
        // Crossfade power after the filters. Opposite polarities in the two buses cannot cancel detection.
        const auto power = [this](double main, double key) { return std::lerp(main * main, key * key, current.keyMix); };
        const double pl = power(il.classic, el.classic);
        const double pr = power(ir.classic, er.classic);
        const auto meter = [this](Cell &cell, double classic, double precise)
        {
            cell.power += detectorSpeed * (classic - cell.power);
            cell.precise.advance(precise, preciseWeights);
        };
        meter(individual[0], pl, power(il.precise, el.precise));
        meter(individual[1], pr, power(ir.precise, er.precise));
        vcaPower[0].advance(power(il.precise, el.precise), vcaWeights);
        vcaPower[1].advance(power(ir.precise, er.precise), vcaWeights);
        const double fastL = vcaPower[0].meanSquare, fastR = vcaPower[1].meanSquare;
        const auto peakPower = std::max(pl, pr);
        linked.power += detectorSpeed * (peakPower - linked.power);
        const double preciseL = individual[0].precise.meanSquare;
        const double preciseR = individual[1].precise.meanSquare;
        const double threshold = -2.0 - 0.40 * current.depth;
        const double gate = std::min(1.0, current.depth / 5.0);
        const double slope = current.slope * gate;
        const double shared = compress(linked, std::max(preciseL, preciseR), threshold, slope);
        const double localL = compress(individual[0], preciseL, threshold, slope);
        const double localR = stereo ? compress(individual[1], preciseR, threshold, slope) : localL;
        const double opticalL = std::min(current.range, stereo ? std::lerp(localL, shared, current.link) : shared);
        const double opticalR = std::min(current.range, stereo ? std::lerp(localR, shared, current.link) : shared);
        if (!anyNew)
        {
            reductionLeft = opticalL;
            reductionRight = opticalR;
        }
        else
        {
            double mixedL = current.weight[0] * opticalL, mixedR = current.weight[0] * opticalR;
            const double mainL = il.precise * il.precise, mainR = ir.precise * ir.precise;
            const double keyL = el.precise * el.precise, keyR = er.precise * er.precise;
            for (std::size_t c = 1; c < characterCount; ++c)
            {
                if (!running[c])
                    continue;
                const auto &spec = characters[c];
                auto &cells = dynamic[c - 1];
                const double k = current.kOf[c] * gate;
                const auto step = [&](DynamicCell &cell, double mainPower, double keyPower, double meanSquare)
                {
                    if (spec.feedback)
                    {
                        const math::FeedbackCell fc{mainPower, keyPower, current.keyMix, threshold, k, spec.kneeDb};
                        double unused = 0.0;
                        const double weight = fc.demand(cell.gain, unused) > cell.gain ? current.attackOf[c]
                                                                                         : current.releaseOf[c];
                        cell.gain = fc.solve(cell.gain, weight);
                    }
                    else
                    {
                        const double level = 10.0 * std::log10(std::max(2.0 * meanSquare, 1.0e-15));
                        const double demand = std::min(40.0, k * math::quadraticKnee(level - threshold, spec.kneeDb));
                        cell.gain += (demand > cell.gain ? current.attackOf[c] : current.releaseOf[c]) * (demand - cell.gain);
                    }
                    cell.memory += (cell.gain > cell.memory ? autoCharge : current.memoryOf[c]) * (cell.gain - cell.memory);
                    return std::max(cell.gain, current.autoRelease * autoMemoryShare * cell.memory);
                };
                const double both = step(cells[0], std::max(mainL, mainR), std::max(keyL, keyR), std::max(fastL, fastR));
                double cl = both, cr = both;
                if (stereo)
                {
                    cl = std::lerp(step(cells[1], mainL, keyL, fastL), both, current.link);
                    cr = std::lerp(step(cells[2], mainR, keyR, fastR), both, current.link);
                }
                mixedL += current.weight[c] * std::min(current.range, cl);
                mixedR += current.weight[c] * std::min(current.range, cr);
            }
            reductionLeft = mixedL;
            reductionRight = mixedR;
        }

        // Lookahead or oversampling asked for a new latency: fade out, switch, fade in (4 ms each way).
        if ((wantedLookahead != lookaheadSamples || wantedFactor != factor) && switchStep >= 0.0)
            switchStep = -1.0 / (switchFadeSeconds * rate);
        const bool colourOn = current.colour > 0.0 || target.colour > 0.0;
        const bool simple = lookaheadSamples == 0 && factor == OversamplingFactor::off && !colourOn
                            && switchStep == 0.0 && channel[0].colourDc == 0.0 && channel[1].colourDc == 0.0;
        const double wetL = current.makeup * linear(-reductionLeft);
        const double wetR = reductionLeft == reductionRight ? wetL : current.makeup * linear(-reductionRight);
        double normalL = 0.0, normalR = 0.0;
        // The delay lines are always written, so a later switch to lookahead reads real audio.
        const std::size_t now = writeIndex;
        writeIndex = (writeIndex + 1) % delaySize;
        if (simple)
        {
            channel[0].audio[now] = l;
            channel[0].gain[now] = wetL;
            channel[1].audio[now] = r;
            channel[1].gain[now] = wetR;
            normalL = l * std::lerp(1.0, wetL, current.mix);
            normalR = r * std::lerp(1.0, wetR, current.mix);
        }
        else
        {
            const auto osLatency = static_cast<std::size_t>(Oversampler::latency(factor));
            const auto total = static_cast<std::size_t>(lookaheadSamples) + osLatency;
            const auto ahead = static_cast<std::size_t>(lookaheadSamples);
            const auto run = [&](Channel &ch, double x, double wet, double reduction)
            {
                // Delay lines hold the input and the wet gain (makeup included) of every sample.
                ch.audio[now] = x;
                ch.gain[now] = wet;
                const double early = ch.audio[(now + delaySize - ahead) % delaySize];
                const double dry = ch.audio[(now + delaySize - total) % delaySize];
                const double delayedWet = ch.gain[(now + delaySize - osLatency) % delaySize];
                double difference = 0.0;
                if (factor != OversamplingFactor::off)
                {
                    Oversampler::Block audioUp{}, gainUp{}, colour{};
                    ch.oversampler.up(factor, early, wet, audioUp, gainUp);
                    if (colourOn)
                        for (std::size_t j = 0; j < Oversampler::factor(factor); ++j)
                            colour[j] = colourDifference(audioUp[j], gainUp[j], reduction);
                    difference = ch.oversampler.down(factor, colour);
                }
                else if (colourOn)
                    difference = colourDifference(early, wet, reduction);
                // The colour stage is asymmetric: its difference goes through a 10 Hz DC blocker.
                ch.colourDc += dcCoefficient * (difference - ch.colourDc);
                if (std::abs(ch.colourDc) < 1.0e-30)
                    ch.colourDc = 0.0;
                difference -= ch.colourDc;
                return (dry * std::lerp(1.0, delayedWet, current.mix) + current.mix * difference) * switchGain;
            };
            normalL = run(channel[0], l, wetL, reductionLeft);
            normalR = stereo ? run(channel[1], r, wetR, reductionRight) : normalL;
            if (switchStep != 0.0)
            {
                switchGain += switchStep;
                if (switchGain <= 0.0)
                {
                    switchGain = 0.0;
                    applyLatency();
                    switchStep = 1.0 / (switchFadeSeconds * rate);
                }
                else if (switchGain >= 1.0)
                {
                    switchGain = 1.0;
                    switchStep = 0.0;
                }
            }
        }
        double outL = normalL, outR = normalR;
        if (current.audition > 0.0)
        {
            // The new characters always listen through the calibrated (Precision) filters.
            const double precise = std::lerp(current.precision, 1.0, 1.0 - current.weight[0]);
            const auto listen = [precise](DetectorSample x) { return std::lerp(x.classic, x.precise, precise); };
            const double listenL = std::lerp(listen(il), stereo ? listen(el) : (listen(el) + listen(er)) * 0.5, current.keyMix);
            outL = std::lerp(normalL, listenL, current.audition);
            if (stereo)
                outR = std::lerp(normalR, std::lerp(listen(ir), listen(er), current.keyMix), current.audition);
        }
        constexpr double ceiling = std::numeric_limits<Sample>::max();
        const double yl = std::clamp(outL, -ceiling, ceiling);
        const double yr = stereo ? std::clamp(outR, -ceiling, ceiling) : yl;
        left[i] = static_cast<Sample>(yl);
        if (stereo)
            right[i] = static_cast<Sample>(yr);
        updateNeedle(inputMeter[0], std::abs(l));
        updateNeedle(inputMeter[1], std::abs(r));
        updateNeedle(outputMeter[0], std::abs(yl));
        updateNeedle(outputMeter[1], std::abs(yr));
        inputPeak = std::max({std::abs(l), std::abs(r), inputPeak * peakDecay});
        outputPeak = std::max({std::abs(yl), std::abs(yr), outputPeak * peakDecay});
    }
}

void OpticalEngine::process(std::span<float> left, std::span<float> right, std::span<const float> kl,
                            std::span<const float> kr) noexcept
{
    processSamples(left, right, kl, kr);
}

void OpticalEngine::process(std::span<double> left, std::span<double> right, std::span<const double> kl,
                            std::span<const double> kr) noexcept
{
    processSamples(left, right, kl, kr);
}

int OpticalEngine::latencyFor(const Controls &c, double sampleRate) noexcept
{
    const double r = std::isfinite(sampleRate) ? std::clamp(sampleRate, 8000.0, 768000.0) : 48000.0;
    return static_cast<int>(std::lround(control(c.lookaheadMs, 0.0, maxLookaheadMs, 0.0) * 0.001 * r))
           + Oversampler::latency(validFactor(c.oversampling));
}

double OpticalEngine::referenceReductionDb(const Controls &c) noexcept
{
    return staticReductionDb(c, referencePeakDbfs);
}

double OpticalEngine::staticReductionDb(const Controls &c, double peakDbfs) noexcept
{
    // Same static path as the engine: threshold and slope from Reduction, knee and ratio of the character, Range.
    const double depth = control(c.reduction, 0.0, 100.0, 48.0);
    const double threshold = -2.0 - 0.40 * depth;
    const double gate = std::min(1.0, depth / 5.0);
    const double peak = control(peakDbfs, -200.0, 60.0, -200.0);
    const double range = control(c.rangeDb, 0.0, 40.0, 40.0);
    const auto character = validCharacter(c.character);
    if (character == Character::optical)
    {
        const double over = peak - threshold;
        const double knee = c.precision ? math::precisionKnee(over) : classicKnee(over);
        const double ratio = control(c.ratio, 1.0, 20.0, 3.0);
        const double slope = (c.limit ? 11.0 / 12.0 : (ratio - 1.0) / ratio) * gate;
        return std::min({40.0, knee * slope, range});
    }
    const auto &spec = characters[characterIndex(character)];
    const double r = ratioFor(c, spec);
    if (spec.feedback)
    {
        const math::FeedbackCell fc{std::pow(10.0, peak / 10.0), 0.0, 0.0, threshold, (r - 1.0) * gate, spec.kneeDb};
        return std::min(fc.solve(0.0, 1.0), range);
    }
    return std::min({40.0, (1.0 - 1.0 / r) * gate * math::quadraticKnee(peak - threshold, spec.kneeDb), range});
}

double OpticalEngine::attackMsFor(const Controls &c) noexcept
{
    const auto character = validCharacter(c.character);
    const double knob = control(c.attackMs, 1.0, 40.0, 8.0);
    return character == Character::optical ? knob : mapAttackMs(characters[characterIndex(character)], knob);
}

double OpticalEngine::releaseSFor(const Controls &c) noexcept
{
    const auto character = validCharacter(c.character);
    const double recovery = control(c.recoveryPercent, 50.0, 200.0, 100.0);
    return character == Character::optical ? 0.080 * recovery / 100.0
                                           : mapReleaseS(characters[characterIndex(character)], recovery);
}

MeterValues OpticalEngine::meters() const noexcept
{
    const auto vu = [](const auto &m)
    { return static_cast<float>(std::max(-90.0, db(std::max(m[0].level, m[1].level) * pi * 0.5) + 18.0)); };
    return {vu(inputMeter), vu(outputMeter), static_cast<float>(std::max(reductionLeft, reductionRight)),
            static_cast<float>(std::max(-108.0, db(outputPeak))),
            static_cast<float>(std::max(-108.0, db(inputPeak))),
            static_cast<float>(reductionLeft), static_cast<float>(reductionRight)};
}
} // namespace luma
