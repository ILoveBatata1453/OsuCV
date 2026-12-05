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
        bool checkedHeader = false;
        while (std::getline(file, line)) {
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

            std::stringstream ss(line);
            std::string stageId, scoreStr, rank;
            if (std::getline(ss, stageId, ',') &&
                std::getline(ss, scoreStr, ',') &&
                std::getline(ss, rank)) {
                stageId = trim(stageId);
                scoreStr = trim(scoreStr);
                rank = trim(rank);
                if (stageId.empty()) continue;
                if (rank.empty()) rank = "D";
                try {
                    int score = std::max(0, std::stoi(scoreStr));
                    scores_[stageId] = {score, rank};
                } catch (...) {
                    // linha invalida, ignora
                }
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

    // Atualiza (em memoria) o recorde se o novo score for maior.
    // Retorna true se houve atualizacao.
    bool update(const std::string& stageId, int score, const std::string& rank) {
        auto it = scores_.find(stageId);
        if (it == scores_.end() || score > it->second.bestScore) {
            scores_[stageId] = {std::max(0, score), rank.empty() ? "D" : rank};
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
    static std::string trim(const std::string& s) {
        size_t a = s.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) return "";
        size_t b = s.find_last_not_of(" \t\r\n");
        return s.substr(a, b - a + 1);
    }

    std::string filepath_ = "scores.csv";
    std::unordered_map<std::string, StageScore> scores_;
};