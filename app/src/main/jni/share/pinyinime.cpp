/*
 * Copyright (C) 2009 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <stdlib.h>
#include <string.h>
#include <vector>
#include <string>
#include <algorithm>
#include <stdio.h>
#include <stdio.h>
#include "../include/pinyinime.h"
#include "../include/dicttrie.h"
#include "../include/matrixsearch.h"
#include "../include/spellingtrie.h"

#ifdef __cplusplus
extern "C" {
#endif

  using namespace ime_pinyin;

  // The maximum number of the prediction items.
  static const size_t kMaxPredictNum = 500;

  // Used to search Pinyin string and give the best candidate.
  MatrixSearch* matrix_search = NULL;
  static MatrixSearch* correction_search = NULL;
  static const size_t kMaxCorrectionCandidates = 4;
  static std::vector<std::string> g_corrections;
  static std::vector<bool> g_correction_flags;
  static const char kCorrectionAdjacent[][3] = {
      "qp", "aw", "ws", "ed", "df", "fg", "gh", "hj", "jk", "kl",
      "az", "sx", "dc", "fv", "gb", "hn", "jm",
      "qa", "ws", "ed", "rf", "tg", "yh", "uj", "ik", "op",
  };
  static bool is_full_syllable_string(const char *py, size_t len) {
    if (len == 0 || len > 32) return false;
    uint16 ids[16], start_pos[17];
    bool last_pre = false;
    SpellingParser parser;
    uint16 n = parser.splstr_to_idxs_f(py, (uint16)len, ids, start_pos, 16, last_pre);
    return n > 0 && start_pos[n] == len;
  }
  static void utf16_to_utf8(const char16 *s, std::string &out) {
    out.clear();
    char buf[256]; size_t pos = 0;
    for (size_t j = 0; s[j] && pos + 4 < sizeof(buf); j++) {
      uint16 c = s[j];
      if (c < 0x80) buf[pos++] = (char)c;
      else if (c < 0x800) { buf[pos++] = (char)(0xC0 | (c >> 6)); buf[pos++] = (char)(0x80 | (c & 0x3F)); }
      else { buf[pos++] = (char)(0xE0 | (c >> 12)); buf[pos++] = (char)(0x80 | ((c >> 6) & 0x3F)); buf[pos++] = (char)(0x80 | (c & 0x3F)); }
    }
    buf[pos] = '\0'; out.assign(buf);
  }
  bool im_open_correction_decoder(const char *fn_sys_dict, const char *fn_usr_dict) {
    if (NULL != correction_search) delete correction_search;
    correction_search = new MatrixSearch();
    return NULL != correction_search && correction_search->init(fn_sys_dict, fn_usr_dict);
  }
  bool im_open_correction_decoder_fd(int sys_fd, long start_offset, long length,
                                     const char *fn_usr_dict) {
    if (NULL != correction_search) delete correction_search;
    correction_search = new MatrixSearch();
    return NULL != correction_search &&
        correction_search->init_fd(sys_fd, start_offset, length, fn_usr_dict);
  }
  void im_close_correction_decoder() {
    if (NULL != correction_search) { correction_search->close(); delete correction_search; }
    correction_search = NULL; g_corrections.clear(); g_correction_flags.clear();
  }
  size_t im_get_correction_count() { return g_corrections.size(); }
  const char *im_get_correction(size_t index) {
    return index < g_corrections.size() ? g_corrections[index].c_str() : NULL;
  }
  bool im_is_correction(size_t index) {
    return index < g_correction_flags.size() && g_correction_flags[index];
  }
  // Is py a complete, "clean" syllable string (no 1-letter syllable)?
  static bool is_clean_syllable_string(const char *py, size_t len) {
    if (len == 0 || len > 32) return false;
    uint16 ids[16], sp[17];
    bool last_pre = false;
    SpellingParser parser;
    uint16 n = parser.splstr_to_idxs_f(py, (uint16)len, ids, sp, 16, last_pre);
    if (n == 0 || sp[n] != len) return false;
    for (uint16 i = 0; i < n; i++) {
      if (sp[i + 1] - sp[i] < 2) return false;  // suspicious 1-letter syllable
    }
    return true;
  }

  size_t im_search_with_correction(const char *pybuf, size_t pylen,
                                   size_t min_exact) {
    if (NULL == matrix_search) return 0;
    size_t exact_num = matrix_search->search(pybuf, pylen);
    g_corrections.clear();
    g_correction_flags.clear();
    if (NULL == correction_search || NULL == pybuf || pylen == 0)
      return exact_num;
    // Clean complete Pinyin strings (renrenrenren / nihao / shenme / xiexie)
    // are never touched. Strings with invalid or 1-letter tail syllables
    // (shenem, niho) enter tier 2.
    if (exact_num >= min_exact && is_clean_syllable_string(pybuf, pylen))
      return exact_num;

    std::vector<std::string> variants;
    uint16 idxs[kMaxLemmaSize], starts[kMaxLemmaSize + 1];
    bool last_pre = false;
    SpellingParser parser;
    uint16 n = parser.splstr_to_idxs_f(pybuf, (uint16)pylen, idxs, starts,
                                       kMaxLemmaSize, last_pre);
    char seg[32], fixed[64], tmp[32];
    const char kVowels[] = "aeiou";

    // Generate 1-edit variants by merging two adjacent exact segments and
    // correcting the merged segment only (keeps earlier syllables intact).
    // Also handle the case where the tail is not parsed at all: take the last
    // 2..4 typed letters as the editable segment.
    uint16 pairs = n > 0 ? n - 1 : 0;
    for (uint16 s = 0; s <= pairs; s++) {
      uint16 a, b;
      if (n > 0 && s < pairs) {
        a = starts[s]; b = starts[s + 2];
      } else {
        // Editable tail: last 3 or 4 letters of the typed string.
        a = (uint16)(pylen > 3 ? pylen - 3 : 0);
        b = (uint16)pylen;
      }
      if (b <= a || b - a > 7) continue;
      uint16 mlen = b - a;
      memcpy(seg, pybuf + a, mlen); seg[mlen] = '\0';

      // Helper lambda: emit a candidate only if the whole fixed string is a
      // clean syllable string (no leftover letters, no 1-letter syllable).
      auto emit = [&](const char *newseg, size_t nlen) {
        if (nlen < 2 || nlen > 7) return;
        memcpy(fixed, pybuf, a);
        memcpy(fixed + a, newseg, nlen);
        memcpy(fixed + a + nlen, pybuf + b, pylen - b);
        fixed[pylen - mlen + nlen] = '\0';
        if (is_clean_syllable_string(fixed, pylen - mlen + nlen)) variants.push_back(std::string(fixed));
      };

      // 1) Adjacent transposition (em -> me).
      for (uint16 i = 0; i + 1 < mlen; i++) {
        memcpy(tmp, seg, mlen); tmp[mlen] = '\0';
        char t = tmp[i]; tmp[i] = tmp[i + 1]; tmp[i + 1] = t;
        emit(tmp, mlen);
      }
      // 2) Adjacent QWERTY key substitution.
      for (uint16 i = 0; i < mlen; i++) {
        for (size_t k = 0; k < sizeof(kCorrectionAdjacent)/sizeof(kCorrectionAdjacent[0]); k++) {
          char c1 = kCorrectionAdjacent[k][0], c2 = kCorrectionAdjacent[k][1];
          if (seg[i] != c1 && seg[i] != c2) continue;
          memcpy(tmp, seg, mlen); tmp[mlen] = '\0';
          tmp[i] = seg[i] == c1 ? c2 : c1;
          emit(tmp, mlen);
        }
      }
      // 3) Omission (delete one letter).
      for (uint16 i = 0; i < mlen; i++) {
        memcpy(tmp, seg, i); memcpy(tmp + i, seg + i + 1, mlen - i - 1);
        tmp[mlen - 1] = '\0';
        emit(tmp, mlen - 1);
      }
      // 4) Insertion of a vowel at a consonant/vowel or vowel/consonant
      // boundary (recover missed keystroke, e.g. ho -> hao), avoiding
      // nonsense insertions inside a vowel run or before a vowel.
      for (uint16 i = 0; i <= mlen; i++) {
        bool prev_v = i > 0 && strchr(kVowels, seg[i - 1]) != NULL;
        bool next_v = i < mlen && strchr(kVowels, seg[i]) != NULL;
        if (prev_v && next_v) continue;
        for (size_t v = 0; v < sizeof(kVowels) - 1; v++) {
          memcpy(tmp, seg, i); tmp[i] = kVowels[v];
          memcpy(tmp + i + 1, seg + i, mlen - i); tmp[mlen + 1] = '\0';
          emit(tmp, mlen + 1);
        }
      }
    }
    // Also try 1-edit corrections on the entire string when it ends with a
    // suspicious (1-letter) syllable, e.g. shenem -> shenme.
    if (n > 0 && starts[n] == pylen && starts[n] - starts[n - 1] == 1) {
      char all[32];
      memcpy(all, pybuf, pylen); all[pylen] = '\0';
      for (uint16 i = 0; i + 1 < pylen; i++) {
        if (all[i] == all[i + 1]) continue;
        memcpy(tmp, all, pylen + 1);
        char t = tmp[i]; tmp[i] = tmp[i + 1]; tmp[i + 1] = t;
      }
      for (uint16 i = 0; i < pylen; i++) {
        for (size_t k = 0; k < sizeof(kCorrectionAdjacent)/sizeof(kCorrectionAdjacent[0]); k++) {
          char c1 = kCorrectionAdjacent[k][0], c2 = kCorrectionAdjacent[k][1];
          if (all[i] != c1 && all[i] != c2) continue;
          memcpy(tmp, all, pylen + 1);
          tmp[i] = all[i] == c1 ? c2 : c1;
        }
      }
    }
    std::sort(variants.begin(), variants.end());
    variants.erase(std::unique(variants.begin(), variants.end()), variants.end());

    std::string exact_str;
    std::vector<std::string> exact;
    char16 buf16[kMaxLemmaSize + 2];
    for (size_t id = 0; id < exact_num; id++) {
      if (matrix_search->get_candidate(id, buf16, kMaxLemmaSize + 2)) {
        utf16_to_utf8(buf16, exact_str); exact.push_back(exact_str);
      }
    }
    int saved_mask = SpellingParser::get_fuzzy_mask();
    SpellingParser::set_fuzzy_mask(0);
    size_t min_chars = 2;
    for (size_t v = 0; v < variants.size() && g_corrections.size() < kMaxCorrectionCandidates; v++) {
      correction_search->reset_search();
      size_t m = correction_search->search(variants[v].c_str(), variants[v].size());
      if (m == 0) continue;
      for (size_t id = 0; id < m && g_corrections.size() < kMaxCorrectionCandidates; id++) {
        if (!correction_search->get_candidate(id, buf16, kMaxLemmaSize + 2)) continue;
        size_t chars = 0;
        for (size_t j = 0; buf16[j]; j++) chars++;
        if (chars < min_chars) continue;
        utf16_to_utf8(buf16, exact_str);
        bool dup = false;
        for (size_t e = 0; e < exact.size(); e++) if (exact[e] == exact_str) { dup = true; break; }
        if (!dup) for (size_t e = 0; e < g_corrections.size(); e++) if (g_corrections[e] == exact_str) { dup = true; break; }
        if (!dup) { g_corrections.push_back(exact_str); g_correction_flags.push_back(true); }
      }
    }
    SpellingParser::set_fuzzy_mask(saved_mask);
    return exact_num;
  }

  char16 predict_buf[kMaxPredictNum][kMaxPredictSize + 1];

  bool im_open_decoder(const char *fn_sys_dict, const char *fn_usr_dict) {
    if (NULL != matrix_search)
      delete matrix_search;

    matrix_search = new MatrixSearch();
    if (NULL == matrix_search) {
      return false;
    }

    return matrix_search->init(fn_sys_dict, fn_usr_dict);
  }

  bool im_open_decoder_fd(int sys_fd, long start_offset, long length,
                          const char *fn_usr_dict) {
    if (NULL != matrix_search)
      delete matrix_search;

    matrix_search = new MatrixSearch();
    if (NULL == matrix_search)
      return false;

    return matrix_search->init_fd(sys_fd, start_offset, length, fn_usr_dict);
  }

  void im_close_decoder() {
    im_close_correction_decoder();
    if (NULL != matrix_search) {
      matrix_search->close();
      delete matrix_search;
    }
    matrix_search = NULL;
  }

  void im_set_max_lens(size_t max_sps_len, size_t max_hzs_len) {
    if (NULL != matrix_search) {
      matrix_search->set_max_lens(max_sps_len, max_hzs_len);
    }
  }

  void im_flush_cache() {
    if (NULL != matrix_search)
      matrix_search->flush_cache();
  }

  bool im_pin_lemma(const uint16 *word_str, const uint16 *spl_ids,
                    uint16 lemma_len) {
    if (NULL == matrix_search)
      return false;
    return matrix_search->pin_user_lemma(word_str, spl_ids, lemma_len);
  }

  bool im_remove_lemma(const uint16 *word_str, const uint16 *spl_ids,
                       uint16 lemma_len) {
    if (NULL == matrix_search)
      return false;
    return matrix_search->remove_user_lemma(word_str, spl_ids, lemma_len);
  }

  bool im_get_candidate_lemma_ids(size_t cand_id, uint16 *word_str,
                                  uint16 *spl_ids, uint16 *lemma_len,
                                  size_t max_len) {
    if (NULL == matrix_search)
      return false;
    return matrix_search->get_candidate_lemma_ids(
        cand_id, word_str, spl_ids, lemma_len, max_len);
  }

  bool im_clear_user_dict() {
    if (NULL == matrix_search)
      return false;
    return matrix_search->clear_user_dict();
  }

  void im_set_fuzzy_mask(int mask) {
    SpellingParser::set_fuzzy_mask(mask);
  }

  // To be updated.
  size_t im_search(const char* pybuf, size_t pylen) {
    if (NULL == matrix_search)
      return 0;

    g_corrections.clear();
    g_correction_flags.clear();
    matrix_search->search(pybuf, pylen);
    return matrix_search->get_candidate_num();
  }

  size_t im_delsearch(size_t pos, bool is_pos_in_splid,
                      bool clear_fixed_this_step) {
    if (NULL == matrix_search)
      return 0;
    matrix_search->delsearch(pos, is_pos_in_splid, clear_fixed_this_step);
    return matrix_search->get_candidate_num();
  }

  void im_reset_search() {
    if (NULL == matrix_search)
      return;

    matrix_search->reset_search();
  }

  // To be removed
  size_t im_add_letter(char ch) {
    return 0;
  }

  const char* im_get_sps_str(size_t *decoded_len) {
    if (NULL == matrix_search)
      return NULL;

    return matrix_search->get_pystr(decoded_len);
  }

  char16* im_get_candidate(size_t cand_id, char16* cand_str,
                        size_t max_len) {
    if (NULL == matrix_search)
      return NULL;

    return matrix_search->get_candidate(cand_id, cand_str, max_len);
  }

  size_t im_get_spl_start_pos(const uint16 *&spl_start) {
    if (NULL == matrix_search)
      return 0;

    return matrix_search->get_spl_start(spl_start);
  }

  size_t im_choose(size_t choice_id) {
    if (NULL == matrix_search)
      return 0;

    return matrix_search->choose(choice_id);
  }

  size_t im_cancel_last_choice() {
    if (NULL == matrix_search)
      return 0;

    return matrix_search->cancel_last_choice();
  }

  size_t im_get_fixed_len() {
    if (NULL == matrix_search)
      return 0;

    return matrix_search->get_fixedlen();
  }

  // To be removed
  bool im_cancel_input() {
    return true;
  }


  size_t im_get_predicts(const char16 *his_buf,
                         char16 (*&pre_buf)[kMaxPredictSize + 1]) {
    if (NULL == his_buf)
      return 0;

    size_t fixed_len = utf16_strlen(his_buf);
    const char16 *fixed_ptr = his_buf;
    if (fixed_len > kMaxPredictSize) {
      fixed_ptr += fixed_len - kMaxPredictSize;
      fixed_len = kMaxPredictSize;
    }

    pre_buf = predict_buf;
    return matrix_search->get_predicts(his_buf, pre_buf, kMaxPredictNum);
  }

  void im_enable_shm_as_szm(bool enable) {
    SpellingTrie &spl_trie = SpellingTrie::get_instance();
    spl_trie.szm_enable_shm(enable);
  }

  void im_enable_ym_as_szm(bool enable) {
    SpellingTrie &spl_trie = SpellingTrie::get_instance();
    spl_trie.szm_enable_ym(enable);
  }

#ifdef __cplusplus
}
#endif
