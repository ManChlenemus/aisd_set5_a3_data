#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>

class RandomStreamGen {
public:
    struct Options {
        std::size_t min_len = 1;
        std::size_t max_len = 30;
        std::size_t stream_size = 0;
        uint64_t seed = 0;
    };

    explicit RandomStreamGen(const Options& opt)
        : RandomStreamGen(opt.stream_size, opt.seed, opt.min_len, opt.max_len) {}

    explicit RandomStreamGen(std::size_t stream_size,
                             uint64_t seed = 0,
                             std::size_t min_len = 1,
                             std::size_t max_len = 30)
        : min_len_(min_len),
          max_len_(max_len),
          seed_(seed) {
        if (min_len_ == 0 || min_len_ > max_len_ || max_len_ > 30) {
            throw std::invalid_argument("Invalid string length bounds");
        }
        if (stream_size == 0) {
            return;
        }
        if (seed_ == 0) {
            std::random_device rd;
            seed_ = (static_cast<uint64_t>(rd()) << 32) ^ rd();
        }
        std::mt19937_64 rng(seed_);
        stream_.reserve(stream_size);
        for (std::size_t i = 0; i < stream_size; ++i) {
            stream_.push_back(random_string(rng, min_len_, max_len_));
        }
    }

    const std::vector<std::string>& data() const { return stream_; }
    std::size_t size() const { return stream_.size(); }

    std::vector<std::size_t> step_prefix_sizes_by_percent(double step_percent) const {
        if (step_percent <= 0.0 || step_percent > 100.0) {
            throw std::invalid_argument("step_percent must be in (0, 100]");
        }
        std::vector<std::size_t> sizes;
        if (stream_.empty()) {
            return sizes;
        }
        const std::size_t n_size = stream_.size();
        const double n = static_cast<double>(n_size);
        double p = step_percent;
        std::size_t last = 0;
        while (p < 100.0 - 1e-9) {
            std::size_t size = static_cast<std::size_t>(std::ceil(n * (p / 100.0)));
            if (size > n_size) {
                size = n_size;
            }
            if (size > last) {
                sizes.push_back(size);
                last = size;
            }
            p += step_percent;
        }
        if (last < n_size) {
            sizes.push_back(n_size);
        }
        return sizes;
    }

    std::vector<std::size_t> step_prefix_sizes_by_parts(std::size_t parts) const {
        if (parts == 0) {
            throw std::invalid_argument("parts must be > 0");
        }
        std::vector<std::size_t> sizes;
        if (stream_.empty()) {
            return sizes;
        }
        const std::size_t n = stream_.size();
        std::size_t last = 0;
        for (std::size_t i = 1; i <= parts; ++i) {
            std::size_t size = (n * i + parts - 1) / parts;
            if (size > n) {
                size = n;
            }
            if (size > last) {
                sizes.push_back(size);
                last = size;
            }
        }
        if (last < n) {
            sizes.push_back(n);
        }
        return sizes;
    }

private:
    std::vector<std::string> stream_;
    std::size_t min_len_;
    std::size_t max_len_;
    uint64_t seed_;

    static std::string random_string(std::mt19937_64& rng,
                                     std::size_t min_len,
                                     std::size_t max_len) {
        static const char kAlphabet[] =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
            "abcdefghijklmnopqrstuvwxyz"
            "0123456789"
            "-";
        static const std::size_t kAlphabetLen = sizeof(kAlphabet) - 1;

        std::uniform_int_distribution<std::size_t> len_dist(min_len, max_len);
        std::uniform_int_distribution<std::size_t> ch_dist(0, kAlphabetLen - 1);

        std::size_t len = len_dist(rng);
        std::string s;
        s.reserve(len);
        for (std::size_t i = 0; i < len; ++i) {
            s.push_back(kAlphabet[ch_dist(rng)]);
        }
        return s;
    }
};

class HashFuncGen {
public:
    explicit HashFuncGen(uint64_t seed = 0) : seed_(seed) {
        if (seed_ == 0) {
            std::random_device rd;
            seed_ = (static_cast<uint64_t>(rd()) << 32) ^ rd();
        }
    }

    uint32_t operator()(const std::string& s) const {
        uint64_t h = 1469598103934665603ULL ^ seed_;
        for (unsigned char c : s) {
            h ^= static_cast<uint64_t>(c);
            h *= 1099511628211ULL;
        }
        h = mix(h);
        return static_cast<uint32_t>(h & 0xFFFFFFFFu);
    }

private:
    uint64_t seed_;

    static uint64_t mix(uint64_t x) {
        x ^= x >> 33;
        x *= 0xff51afd7ed558ccdULL;
        x ^= x >> 33;
        x *= 0xc4ceb9fe1a85ec53ULL;
        x ^= x >> 33;
        return x;
    }
};

class HyperLogLog {
public:
    explicit HyperLogLog(uint8_t b)
        : b_(b), m_(static_cast<std::size_t>(1u << b)), registers_(m_, 0) {
        if (b_ < 4 || b_ > 16) {
            throw std::invalid_argument("b must be in [4,16]");
        }
    }

    void reset() {
        std::fill(registers_.begin(), registers_.end(), 0);
    }

    void add(uint32_t hash) {
        uint32_t idx = hash >> (32 - b_);
        uint32_t w = hash << b_;
        uint8_t r = rho(w, static_cast<uint8_t>(32 - b_));
        if (r > registers_[idx]) {
            registers_[idx] = r;
        }
    }

    double estimate() const {
        const double m = static_cast<double>(m_);
        double sum = 0.0;
        std::size_t zeros = 0;
        for (uint8_t v : registers_) {
            if (v == 0) {
                ++zeros;
            }
            sum += std::ldexp(1.0, -static_cast<int>(v));
        }
        double alpha = alpha_m(m_);
        double e = alpha * m * m / sum;

        if (e <= 2.5 * m && zeros > 0) {
            e = m * std::log(m / static_cast<double>(zeros));
        } else if (e > (1.0 / 30.0) * 4294967296.0) {
            e = -4294967296.0 * std::log(1.0 - (e / 4294967296.0));
        }
        return e;
    }

    std::size_t m() const { return m_; }
    uint8_t b() const { return b_; }

private:
    uint8_t b_;
    std::size_t m_;
    std::vector<uint8_t> registers_;

    static uint8_t rho(uint32_t w, uint8_t max_bits) {
        uint8_t r = 1;
        for (uint8_t i = 0; i < max_bits; ++i) {
            if (w & 0x80000000u) {
                return r;
            }
            w <<= 1;
            ++r;
        }
        return static_cast<uint8_t>(max_bits + 1);
    }

    static double alpha_m(std::size_t m) {
        if (m == 16) return 0.673;
        if (m == 32) return 0.697;
        if (m == 64) return 0.709;
        return 0.7213 / (1.0 + 1.079 / static_cast<double>(m));
    }
};

struct StepResult {
    std::size_t prefix_size = 0;
    std::size_t exact = 0;
    double estimate = 0.0;
    double estimate_improved = 0.0;
};

struct IndexStats {
    double chi_square = 0.0;
    std::size_t min_count = 0;
    std::size_t max_count = 0;
    double mean = 0.0;
};

static IndexStats index_distribution_stats(const std::vector<std::string>& data,
                                           const HashFuncGen& h,
                                           uint8_t b) {
    const std::size_t m = static_cast<std::size_t>(1u << b);
    std::vector<std::size_t> counts(m, 0);
    for (const auto& s : data) {
        uint32_t hash = h(s);
        std::size_t idx = static_cast<std::size_t>(hash >> (32 - b));
        ++counts[idx];
    }

    IndexStats st;
    if (!counts.empty()) {
        st.min_count = *std::min_element(counts.begin(), counts.end());
        st.max_count = *std::max_element(counts.begin(), counts.end());
    }
    st.mean = data.empty() ? 0.0 : static_cast<double>(data.size()) / static_cast<double>(m);

    if (!data.empty()) {
        const double expected = st.mean;
        double chi = 0.0;
        for (std::size_t c : counts) {
            double diff = static_cast<double>(c) - expected;
            chi += (diff * diff) / expected;
        }
        st.chi_square = chi;
    }
    return st;
}

static std::vector<StepResult> analyze_stream(const std::vector<std::string>& data,
                                              const std::vector<std::size_t>& steps,
                                              const HashFuncGen& h,
                                              HyperLogLog& hll) {
    std::vector<StepResult> results;
    results.reserve(steps.size());

    std::unordered_set<std::string> seen;
    seen.reserve(data.size());

    std::size_t step_idx = 0;
    for (std::size_t i = 0; i < data.size(); ++i) {
        const std::string& s = data[i];
        seen.insert(s);
        hll.add(h(s));

        if (step_idx < steps.size() && (i + 1) == steps[step_idx]) {
            StepResult r;
            r.prefix_size = steps[step_idx];
            r.exact = seen.size();
            r.estimate = hll.estimate();
            results.push_back(r);
            ++step_idx;
            if (step_idx == steps.size()) {
                break;
            }
        }
    }
    return results;
}

static std::vector<StepResult> analyze_stream_improved(
    const std::vector<std::string>& data,
    const std::vector<std::size_t>& steps,
    const std::vector<HashFuncGen>& hashes,
    std::vector<HyperLogLog>& hlls) {

    const std::size_t k = hashes.size();
    std::vector<StepResult> results;
    results.reserve(steps.size());

    std::unordered_set<std::string> seen;
    seen.reserve(data.size());

    std::size_t step_idx = 0;
    for (std::size_t i = 0; i < data.size(); ++i) {
        const std::string& s = data[i];
        seen.insert(s);
        for (std::size_t j = 0; j < k; ++j) {
            hlls[j].add(hashes[j](s));
        }

        if (step_idx < steps.size() && (i + 1) == steps[step_idx]) {
            StepResult r;
            r.prefix_size = steps[step_idx];
            r.exact = seen.size();

            double sum_est = 0.0;
            for (std::size_t j = 0; j < k; ++j) {
                sum_est += hlls[j].estimate();
            }
            r.estimate_improved = sum_est / static_cast<double>(k);
            // also keep the first estimator to compare directly
            r.estimate = hlls.empty() ? 0.0 : hlls.front().estimate();

            results.push_back(r);
            ++step_idx;
            if (step_idx == steps.size()) {
                break;
            }
        }
    }
    return results;
}

int main() {
    const std::size_t kNumStreams = 5;
    const std::size_t kStreamSize = 50000;
    const double kStepPercent = 5.0;
    const uint8_t kB = 10; // m = 2^B registers
    const uint64_t kBaseSeed = 12345;
    const uint64_t kHashSeed = 98765;
    const std::size_t kReplicas = 3; // for improved estimator (variance reduction)

    std::vector<std::vector<StepResult>> all_results;
    std::vector<std::vector<StepResult>> all_results_improved;
    all_results.reserve(kNumStreams);
    all_results_improved.reserve(kNumStreams);

    std::vector<std::size_t> steps;

    for (std::size_t i = 0; i < kNumStreams; ++i) {
        RandomStreamGen::Options opt;
        opt.stream_size = kStreamSize;
        opt.min_len = 1;
        opt.max_len = 30;
        opt.seed = kBaseSeed + i * 101;

        RandomStreamGen gen(opt);
        if (steps.empty()) {
            steps = gen.step_prefix_sizes_by_percent(kStepPercent);
        }

        HashFuncGen h(kHashSeed);
        HyperLogLog hll(kB);

        // Improved: k independent hashes + HLLs, then average estimates
        std::vector<HashFuncGen> hashes;
        hashes.reserve(kReplicas);
        for (std::size_t r = 0; r < kReplicas; ++r) {
            hashes.emplace_back(kHashSeed + 1000 + static_cast<uint64_t>(r));
        }
        std::vector<HyperLogLog> hlls;
        hlls.reserve(kReplicas);
        for (std::size_t r = 0; r < kReplicas; ++r) {
            hlls.emplace_back(kB);
        }

        if (i == 0) {
            IndexStats idx_st = index_distribution_stats(gen.data(), h, kB);
            std::cout << "Index distribution (B=" << static_cast<int>(kB) << "):\n";
            std::cout << "  min=" << idx_st.min_count
                      << ", max=" << idx_st.max_count
                      << ", mean=" << std::fixed << std::setprecision(2) << idx_st.mean
                      << ", chi^2=" << std::fixed << std::setprecision(2) << idx_st.chi_square
                      << "\n";
        }

        auto results = analyze_stream(gen.data(), steps, h, hll);
        auto results_impr = analyze_stream_improved(gen.data(), steps, hashes, hlls);
        all_results.push_back(std::move(results));
        all_results_improved.push_back(std::move(results_impr));
    }

    std::ofstream per_stream("stream_results.csv");
    per_stream << "stream_id,step_index,prefix_size,exact,estimate\n";
    for (std::size_t s = 0; s < all_results.size(); ++s) {
        const auto& res = all_results[s];
        for (std::size_t t = 0; t < res.size(); ++t) {
            per_stream << s << "," << t << "," << res[t].prefix_size << ","
                       << res[t].exact << "," << std::fixed << std::setprecision(4)
                       << res[t].estimate << "\n";
        }
    }

    std::ofstream per_stream_impr("stream_results_improved.csv");
    per_stream_impr << "stream_id,step_index,prefix_size,exact,estimate_improved\n";
    for (std::size_t s = 0; s < all_results_improved.size(); ++s) {
        const auto& res = all_results_improved[s];
        for (std::size_t t = 0; t < res.size(); ++t) {
            per_stream_impr << s << "," << t << "," << res[t].prefix_size << ","
                            << res[t].exact << "," << std::fixed << std::setprecision(4)
                            << res[t].estimate_improved << "\n";
        }
    }

    std::ofstream stats("stats.csv");
    stats << "step_index,prefix_size,mean_estimate,std_estimate,mean_exact\n";
    for (std::size_t t = 0; t < steps.size(); ++t) {
        double sum = 0.0;
        double sum_sq = 0.0;
        double sum_exact = 0.0;
        std::size_t count = 0;
        for (const auto& res : all_results) {
            if (t < res.size()) {
                double v = res[t].estimate;
                sum += v;
                sum_sq += v * v;
                sum_exact += static_cast<double>(res[t].exact);
                ++count;
            }
        }
        if (count == 0) {
            continue;
        }
        const double dcount = static_cast<double>(count);
        double mean = sum / dcount;
        double var = 0.0;
        if (count > 1) {
            var = (sum_sq - (sum * sum) / dcount) / (dcount - 1.0);
        }
        double stddev = std::sqrt(std::max(0.0, var));
        double mean_exact = sum_exact / dcount;

        stats << t << "," << steps[t] << "," << std::fixed << std::setprecision(4)
              << mean << "," << stddev << "," << mean_exact << "\n";
    }

    std::ofstream stats_impr("stats_improved.csv");
    stats_impr << "step_index,prefix_size,mean_estimate,std_estimate,mean_exact\n";
    for (std::size_t t = 0; t < steps.size(); ++t) {
        double sum = 0.0;
        double sum_sq = 0.0;
        double sum_exact = 0.0;
        std::size_t count = 0;
        for (const auto& res : all_results_improved) {
            if (t < res.size()) {
                double v = res[t].estimate_improved;
                sum += v;
                sum_sq += v * v;
                sum_exact += static_cast<double>(res[t].exact);
                ++count;
            }
        }
        if (count == 0) {
            continue;
        }
        const double dcount = static_cast<double>(count);
        double mean = sum / dcount;
        double var = 0.0;
        if (count > 1) {
            var = (sum_sq - (sum * sum) / dcount) / (dcount - 1.0);
        }
        double stddev = std::sqrt(std::max(0.0, var));
        double mean_exact = sum_exact / dcount;

        stats_impr << t << "," << steps[t] << "," << std::fixed << std::setprecision(4)
                   << mean << "," << stddev << "," << mean_exact << "\n";
    }

    const std::size_t m = static_cast<std::size_t>(1u << kB);
    const double rel_err_1 = 1.04 / std::sqrt(static_cast<double>(m));
    const double rel_err_2 = 1.30 / std::sqrt(static_cast<double>(m));

    std::cout << "\nSummary:\n";
    std::cout << "  Streams: " << kNumStreams << ", size: " << kStreamSize
              << ", step: " << kStepPercent << "%\n";
    std::cout << "  B=" << static_cast<int>(kB) << ", m=" << m << "\n";
    std::cout << "  Theoretical rel. error: 1.04/sqrt(m)=" << std::fixed << std::setprecision(4)
              << rel_err_1 << ", 1.30/sqrt(m)=" << rel_err_2 << "\n";
    std::cout << "  Output files: stream_results.csv, stats.csv, stream_results_improved.csv, stats_improved.csv\n";

    return 0;
}
