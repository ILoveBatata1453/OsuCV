#pragma once

#include <string>
#include <unordered_map>
#include <fstream>
#include <sstream>
#include <iostream>
#include <algorithm>
#include <cctype>

// Estrutura que guarda o recorde de uma fase.
struct StageScore {
    int bestScore = 0;
    std::string bestRank = "D";
};

// Gerenciador simples de recordes persistidos em scores.csv.
// Formato do arquivo: stage_id,best_score,best_rank
class ScoreManager {
public:
    ScoreManager() = default;

    // Carrega recordes do arquivo scores.csv (se existir).
    void load(const std::string& filename = "scores.csv") {
        filepath_ = filename;
        scores_.clear();
        std::ifstream file(filepath_);
        if (!file.is_open()) {
            return; // arquivo ainda nao existe; comecamos vazios
        }

        std::string line;
        bool firstLine = true;
        bool checkedHeader = false;
        while (std::getline(file, line)) {
            if (firstLine) {
                stripUtf8Bom(line);
                firstLine = false;
            }
            line = trim(line);
            if (line.empty() || line[0] == '#') continue;

            if (!checkedHeader) {
                checkedHeader = true;
                std::string lower = line;
                std::transform(lower.begin(), lower.end(), lower.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (lower.find("stage_id") != std::string::npos ||
                    lower.find("best_score") != std::string::npos) {
                    continue;
                }
            }

            // Divide pelas duas ultimas virgulas para suportar stage_id contendo virgula
            size_t lastComma = line.rfind(',');
            if (lastComma == std::string::npos || lastComma == 0) continue;
            size_t prevComma = line.rfind(',', lastComma - 1);
            if (prevComma == std::string::npos) continue;

            std::string stageId = trim(line.substr(0, prevComma));
            std::string scoreStr = trim(line.substr(prevComma + 1, lastComma - prevComma - 1));
            std::string rank = normalizeRank(trim(line.substr(lastComma + 1)));

            if (stageId.empty()) continue;
            try {
                int score = std::max(0, std::stoi(scoreStr));
                scores_[stageId] = {score, rank};
            } catch (...) {
                // linha invalida, ignora
            }
        }
    }

    // Retorna o melhor score salvo para a fase (0 se nunca jogou).
    int getBestScore(const std::string& stageId) const {
        auto it = scores_.find(stageId);
        return (it != scores_.end()) ? it->second.bestScore : 0;
    }

    // Retorna o melhor rank salvo para a fase ("D" se nunca jogou).
    std::string getBestRank(const std::string& stageId) const {
        auto it = scores_.find(stageId);
        return (it != scores_.end()) ? it->second.bestRank : "D";
    }

    // Atualiza (em memoria) o recorde se o novo score for maior
    // ou se empatar com rank superior. Retorna true se houve atualizacao.
    bool update(const std::string& stageId, int score, const std::string& rank) {
        int clampedScore = std::max(0, score);
        std::string safeRank = normalizeRank(rank);

        auto it = scores_.find(stageId);
        if (it == scores_.end() ||
            clampedScore > it->second.bestScore ||
            (clampedScore == it->second.bestScore &&
             rankPriority(safeRank) > rankPriority(it->second.bestRank))) {
            scores_[stageId] = {clampedScore, safeRank};
            return true;
        }
        return false;
    }

    // Salva todos os recordes no arquivo scores.csv.
    void save() const {
        std::ofstream file(filepath_, std::ios::trunc);
        if (!file.is_open()) {
            std::cerr << "[ScoreManager] Nao foi possivel abrir " << filepath_
                      << " para gravacao." << std::endl;
            return;
        }
        file << "stage_id,best_score,best_rank\n";
        for (const auto& [stageId, sc] : scores_) {
            file << stageId << "," << sc.bestScore << "," << sc.bestRank << "\n";
        }
    }

private:
    static void stripUtf8Bom(std::string& s) {
        if (s.size() >= 3 &&
            static_cast<unsigned char>(s[0]) == 0xEF &&
            static_cast<unsigned char>(s[1]) == 0xBB &&
            static_cast<unsigned char>(s[2]) == 0xBF) {
            s.erase(0, 3);
        }
    }

    static std::string normalizeRank(std::string rank) {
        rank = trim(rank);
        std::transform(rank.begin(), rank.end(), rank.begin(),
                       [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        if (rank.empty()) return "D";
        return rank;
    }

    static int rankPriority(const std::string& rank) {
        const std::string r = normalizeRank(rank);
        if (r == "S") return 5;
        if (r == "A") return 4;
        if (r == "B") return 3;
        if (r == "C") return 2;
        if (r == "D") return 1;
        return 0;
    }

    static std::string trim(const std::string& s) {
        size_t a = s.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) return "";
        size_t b = s.find_last_not_of(" \t\r\n");
        return s.substr(a, b - a + 1);
    }

    std::string filepath_ = "scores.csv";
    std::unordered_map<std::string, StageScore> scores_;
};