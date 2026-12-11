// Internal (built-in) ZL libraries. `#import { name }` finds these without any file.
// Lookup order: file next to the program -> internal library -> ZL_REPOSITORY / ~/.zl/libs.
const map<string,string>& internal_libraries(){
 static const map<string,string> libs={
  {"zai",R"ZLZAI(
// =====================================================================
//  zai tokenizer — byte-level BPE written in ZL
//  Text is turned into bytes, then the most common neighbouring pairs
//  are merged again and again ("BPE"). Every merge becomes a new token.
//  Special tokens like <|user|> are always kept as one token.
// =====================================================================

// ---- fast helpers (fully typed -> compiled to machine code) ----

// is pair (a, b) allowed to merge? (keeps words apart: never glue across a
// space or a new line, and never make a token longer than 32 bytes)
bool zt_allowed(int a, int b, ints first, ints last, ints tlen) {
    if (first[b] == 32 || first[b] == 10 || last[a] == 10) { return false }
    if (tlen[a] + tlen[b] > 32) { return false }
    return true
}

// most frequent allowed pair, as a * V + b  (-1 when nothing repeats)
int zt_best_pair(ints toks, int n, ints counts, int V, ints first, ints last, ints tlen) {
    best = 1
    code = -1
    for (i = 0; i + 1 < n; i++) {
        a = toks[i]
        b = toks[i + 1]
        if (a >= 0 && b >= 0 && zt_allowed(a, b, first, last, tlen)) {
            k = a * V + b
            counts[k] += 1
            c = counts[k]
            if (c > best || (c == best && k < code)) {
                best = c
                code = k
            }
        }
    }
    // clean the table for next time (only the cells we touched)
    for (i = 0; i + 1 < n; i++) {
        a = toks[i]
        b = toks[i + 1]
        if (a >= 0 && b >= 0) { counts[a * V + b] = 0 }
    }
    return code
}

// replace every (a, b) with id, in place; returns the new length
int zt_merge(ints toks, int n, int a, int b, int id) {
    w = 0
    i = 0
    while (i < n) {
        if (i + 1 < n && toks[i] == a && toks[i + 1] == b) {
            toks[w] = id
            i += 2
        } else {
            toks[w] = toks[i]
            i += 1
        }
        w += 1
    }
    return w
}

// does pat appear in data at position pos?
bool zt_match_at(ints data, int pos, ints pat) {
    m = len(pat)
    if (m == 0 || pos + m > len(data)) { return false }
    for (j = 0; j < m; j++) {
        if (data[pos + j] != pat[j]) { return false }
    }
    return true
}

// copy src[0..n) into dst starting at at; returns new end
int zt_append(ints dst, int at, ints src, int n) {
    for (i = 0; i < n; i++) { dst[at + i] = src[i] }
    return at + n
}

// first n items as a new array
ints zt_take(ints src, int n) {
    out = ints(n)
    for (i = 0; i < n; i++) { out[i] = src[i] }
    return out
}

// encode one plain piece of bytes with the learned merges, append to out
int zt_encode_piece(ints data, int start, int end, ints ma, ints mb, int nm, ints out, int at) {
    n = end - start
    if (n <= 0) { return at }
    seg = ints(n)
    for (i = 0; i < n; i++) { seg[i] = data[start + i] }
    for (k = 0; k < nm; k++) {
        if (n < 2) { break }
        n = zt_merge(seg, n, ma[k], mb[k], 256 + k)
    }
    return zt_append(out, at, seg, n)
}

// token ids -> bytes (each token knows where its bytes are in pool)
int zt_decode(ints ids, int n, ints tstart, ints tlen, ints pool, ints out, int V) {
    w = 0
    for (i = 0; i < n; i++) {
        id = ids[i]
        if (id >= 0 && id < V) {
            s = tstart[id]
            for (j = 0; j < tlen[id]; j++) {
                out[w] = pool[s + j]
                w += 1
            }
        }
    }
    return w
}

int zt_decoded_size(ints ids, int n, ints tlen, int V) {
    t = 0
    for (i = 0; i < n; i++) {
        if (ids[i] >= 0 && ids[i] < V) { t += tlen[ids[i]] }
    }
    return t
}

// ---- the tokenizer object ----

module ZaiTokenizer {
    __construct__(self) {
        self.nmerges = 0
        self.vocab = 256
        self.specials = []
        self.special_bytes = []
        self.ma = ints(0)
        self.mb = ints(0)
        self.tstart = ints(0)
        self.tlen = ints(0)
        self.pool = ints(0)
        self.build_table()
    }

    // rebuild the "id -> bytes" table from merges and special tokens
    void build_table(self) {
        int nm = self.nmerges
        int ns = len(self.specials)
        int V = 256 + nm + ns
        ints ma = self.ma
        ints mb = self.mb
        tstart = ints(V)
        tlen = ints(V)
        int total = 256
        for (k = 0; k < nm; k++) { total = total + 64 }
        for (k = 0; k < ns; k++) { total = total + len(self.special_bytes[k]) }
        pool = ints(total)
        int w = 0
        for (b = 0; b < 256; b++) {
            pool[w] = b
            tstart[b] = w
            tlen[b] = 1
            w += 1
        }
        for (k = 0; k < nm; k++) {
            int id = 256 + k
            int a = ma[k]
            int c = mb[k]
            tstart[id] = w
            for (j = 0; j < tlen[a]; j++) {
                pool[w] = pool[tstart[a] + j]
                w += 1
            }
            for (j = 0; j < tlen[c]; j++) {
                pool[w] = pool[tstart[c] + j]
                w += 1
            }
            tlen[id] = tlen[a] + tlen[c]
        }
        for (k = 0; k < ns; k++) {
            ints sb = self.special_bytes[k]
            int id = 256 + nm + k
            tstart[id] = w
            for (j = 0; j < len(sb); j++) {
                pool[w] = sb[j]
                w += 1
            }
            tlen[id] = len(sb)
        }
        self.tstart = tstart
        self.tlen = tlen
        self.pool = pool
        self.vocab = V
    }

    // add a token that is never split, e.g. "<|user|>"
    int add_special(self, text) {
        for (k = 0; k < len(self.specials); k++) {
            if (self.specials[k] == text) { return 256 + self.nmerges + k }
        }
        self.specials.add(text)
        self.special_bytes.add(bytes(text))
        self.build_table()
        return self.vocab - 1
    }

    // learn merges from a text until the vocabulary has `size` tokens
    void train(self, text, size = 512, verbose = true) {
        int ns = len(self.specials)
        int target = size - ns
        if (target <= 256) { target = 257 }
        if (target > 2048) {
            log("[zai] tokenizer: size is limited to 2048, using 2048")
            target = 2048
        }
        // special tokens are taken out of the training text
        clean = text
        for (k = 0; k < ns; k++) { clean = replace(clean, self.specials[k], "\n") }
        ints data = bytes(clean)
        int n = len(data)
        ints toks = copy(data)
        int V = target
        ints counts = ints(V * V)
        ints first = ints(V)
        ints last = ints(V)
        ints tl = ints(V)
        for (b = 0; b < 256; b++) {
            first[b] = b
            last[b] = b
            tl[b] = 1
        }
        ints ma = ints(V)
        ints mb = ints(V)
        int nm = 0
        int id = 256
        while (id < V) {
            int code = zt_best_pair(toks, n, counts, V, first, last, tl)
            if (code < 0) { break }
            int a = code / V
            int c = code % V
            n = zt_merge(toks, n, a, c, id)
            ma[nm] = a
            mb[nm] = c
            first[id] = first[a]
            last[id] = last[c]
            tl[id] = tl[a] + tl[c]
            nm += 1
            id += 1
        }
        self.ma = zt_take(ma, nm)
        self.mb = zt_take(mb, nm)
        self.nmerges = nm
        self.build_table()
        if (verbose) {
            log("[zai] tokenizer learned ", nm, " merges, vocabulary: ", self.vocab, " tokens (text: ", len(data), " bytes -> ", n, " tokens)")
        }
    }

    void trainfile(self, path, size = 512) {
        self.train(f.read(path), size)
    }

    // text -> list of token ids (ints)
    ints encode(self, text) {
        ints data = bytes(text)
        int n = len(data)
        out = ints(n + 1)
        int at = 0
        int nm = self.nmerges
        int ns = len(self.specials)
        ints ma = self.ma
        ints mb = self.mb
        int start = 0
        int i = 0
        while (i < n) {
            int hit = -1
            for (k = 0; k < ns; k++) {
                if (hit < 0) {
                    ints sb = self.special_bytes[k]
                    if (zt_match_at(data, i, sb)) { hit = k }
                }
            }
            if (hit >= 0) {
                at = zt_encode_piece(data, start, i, ma, mb, nm, out, at)
                out[at] = 256 + nm + hit
                at += 1
                ints hb = self.special_bytes[hit]
                i = i + len(hb)
                start = i
            } else {
                i += 1
            }
        }
        at = zt_encode_piece(data, start, n, ma, mb, nm, out, at)
        return zt_take(out, at)
    }

    // token ids -> text
    string decode(self, ids) {
        ints t = ids
        int n = len(t)
        int V = self.vocab
        ints tlen = self.tlen
        out = ints(zt_decoded_size(t, n, tlen, V))
        int m = zt_decode(t, n, self.tstart, tlen, self.pool, out, V)
        return text_of(out, 0, m)
    }

    // the text of one token
    string token(self, id) {
        one = ints(1)
        one[0] = id
        return self.decode(one)
    }

    // text -> list of token texts (handy to see how text is split)
    array tokens(self, text) {
        ints ids = self.encode(text)
        parts = []
        for (i = 0; i < len(ids); i++) { parts.add(self.token(ids[i])) }
        return parts
    }

    int id(self, text) {
        ints ids = self.encode(text)
        if (len(ids) != 1) { return -1 }
        return ids[0]
    }

    int size(self) { return self.vocab }

    // pack into one ints array (used by save and by model files)
    ints pack(self) {
        int nm = self.nmerges
        int ns = len(self.specials)
        int total = 3 + 2 * nm
        for (k = 0; k < ns; k++) { total = total + 1 + len(self.special_bytes[k]) }
        p = ints(total)
        p[0] = 7461
        p[1] = nm
        p[2] = ns
        int w = 3
        ints ma = self.ma
        ints mb = self.mb
        for (k = 0; k < nm; k++) {
            p[w] = ma[k]
            p[w + 1] = mb[k]
            w += 2
        }
        for (k = 0; k < ns; k++) {
            ints sb = self.special_bytes[k]
            p[w] = len(sb)
            w += 1
            for (j = 0; j < len(sb); j++) {
                p[w] = sb[j]
                w += 1
            }
        }
        return p
    }

    void unpack(self, p) {
        ints q = p
        if (len(q) < 3 || q[0] != 7461) {
            log("[zai] not a zai tokenizer")
            return
        }
        int nm = q[1]
        int ns = q[2]
        ma = ints(nm)
        mb = ints(nm)
        int w = 3
        for (k = 0; k < nm; k++) {
            ma[k] = q[w]
            mb[k] = q[w + 1]
            w += 2
        }
        self.ma = ma
        self.mb = mb
        self.nmerges = nm
        self.specials = []
        self.special_bytes = []
        for (k = 0; k < ns; k++) {
            int m = q[w]
            w += 1
            sb = ints(m)
            for (j = 0; j < m; j++) { sb[j] = q[w + j] }
            w = w + m
            self.specials.add(text_of(sb))
            self.special_bytes.add(sb)
        }
        self.build_table()
    }

    void save(self, path) {
        f.savearray(path, self.pack())
        log("[zai] tokenizer saved: ", path)
    }

    void info(self) {
        log("--- zai tokenizer ---")
        log(" vocabulary: ", self.vocab, " tokens (256 bytes + ", self.nmerges, " merges + ", len(self.specials), " special)")
        log(" special tokens: ", self.specials)
    }
}
// =====================================================================
//  zai kernels — the math of neural networks, fully typed so the ZL
//  compiler turns every function into machine code.
//  All tensors live in flat floats arrays; "o..." arguments are offsets.
// =====================================================================

void zk_zero(floats a, int o, int n) {
    for (i = 0; i < n; i++) { a[o + i] = 0.0 }
}

// out[n, o] = b[o] + sum_i inp[n, i] * w[o, i]
void zk_matmul(floats out, int oo, floats inp, int oi, floats p, int ow, int ob, bool hasb, int N, int C, int OC) {
    for (n = 0; n < N; n++) {
        ib = oi + n * C
        rb = oo + n * OC
        for (o = 0; o < OC; o++) {
            val = 0.0
            if (hasb) { val = p[ob + o] }
            wb = ow + o * C
            for (i = 0; i < C; i++) { val = val + inp[ib + i] * p[wb + i] }
            out[rb + o] = val
        }
    }
}

void zk_matmul_back(floats dinp, int odi, floats dp, int odw, int odb, bool hasb, floats dout, int odo, floats inp, int oi, floats p, int ow, int N, int C, int OC) {
    for (n = 0; n < N; n++) {
        db = odi + n * C
        for (o = 0; o < OC; o++) {
            d = dout[odo + n * OC + o]
            wb = ow + o * C
            for (i = 0; i < C; i++) { dinp[db + i] = dinp[db + i] + p[wb + i] * d }
        }
    }
    for (o = 0; o < OC; o++) {
        wb = odw + o * C
        for (n = 0; n < N; n++) {
            d = dout[odo + n * OC + o]
            if (hasb) { dp[odb + o] = dp[odb + o] + d }
            ib = oi + n * C
            for (i = 0; i < C; i++) { dp[wb + i] = dp[wb + i] + inp[ib + i] * d }
        }
    }
}

void zk_layernorm(floats out, int oo, floats mean, int om, floats rstd, int ors, floats inp, int oi, floats p, int ow, int ob, int N, int C) {
    for (n = 0; n < N; n++) {
        xb = oi + n * C
        m = 0.0
        for (i = 0; i < C; i++) { m = m + inp[xb + i] }
        m = m / C
        v = 0.0
        for (i = 0; i < C; i++) {
            x = inp[xb + i] - m
            v = v + x * x
        }
        v = v / C
        s = 1.0 / sqrt(v + 0.00001)
        for (i = 0; i < C; i++) { out[oo + n * C + i] = s * (inp[xb + i] - m) * p[ow + i] + p[ob + i] }
        mean[om + n] = m
        rstd[ors + n] = s
    }
}

void zk_layernorm_back(floats dinp, int odi, floats dp, int odw, int odb, floats dout, int odo, floats inp, int oi, floats p, int ow, floats mean, int om, floats rstd, int ors, int N, int C) {
    for (n = 0; n < N; n++) {
        m = mean[om + n]
        s = rstd[ors + n]
        dm = 0.0
        dmn = 0.0
        for (i = 0; i < C; i++) {
            norm = (inp[oi + n * C + i] - m) * s
            dn = p[ow + i] * dout[odo + n * C + i]
            dm = dm + dn
            dmn = dmn + dn * norm
        }
        dm = dm / C
        dmn = dmn / C
        for (i = 0; i < C; i++) {
            norm = (inp[oi + n * C + i] - m) * s
            g = dout[odo + n * C + i]
            dn = p[ow + i] * g
            dp[odb + i] = dp[odb + i] + g
            dp[odw + i] = dp[odw + i] + norm * g
            dinp[odi + n * C + i] = dinp[odi + n * C + i] + (dn - dm - norm * dmn) * s
        }
    }
}

// causal multi-head self-attention; inp holds q, k, v side by side (3C per row)
void zk_attention(floats out, int oo, floats preatt, int opa, floats att, int oa, floats inp, int oi, int B, int T, int C, int NH) {
    C3 = C * 3
    hs = C / NH
    scale = 1.0 / sqrt(hs)
    for (b = 0; b < B; b++) {
        for (t = 0; t < T; t++) {
            for (h = 0; h < NH; h++) {
                q = oi + b * T * C3 + t * C3 + h * hs
                pb = opa + b * NH * T * T + h * T * T + t * T
                ab = oa + b * NH * T * T + h * T * T + t * T
                mx = -10000.0
                for (t2 = 0; t2 <= t; t2++) {
                    k = oi + b * T * C3 + t2 * C3 + h * hs + C
                    val = 0.0
                    for (i = 0; i < hs; i++) { val = val + inp[q + i] * inp[k + i] }
                    val = val * scale
                    if (val > mx) { mx = val }
                    preatt[pb + t2] = val
                }
                sum = 0.0
                for (t2 = 0; t2 <= t; t2++) {
                    ev = exp(preatt[pb + t2] - mx)
                    sum = sum + ev
                    att[ab + t2] = ev
                }
                inv = 0.0
                if (sum > 0.0) { inv = 1.0 / sum }
                for (t2 = 0; t2 < T; t2++) {
                    if (t2 <= t) { att[ab + t2] = att[ab + t2] * inv } else { att[ab + t2] = 0.0 }
                }
                ob = oo + b * T * C + t * C + h * hs
                for (i = 0; i < hs; i++) { out[ob + i] = 0.0 }
                for (t2 = 0; t2 <= t; t2++) {
                    vb = oi + b * T * C3 + t2 * C3 + h * hs + C * 2
                    a = att[ab + t2]
                    for (i = 0; i < hs; i++) { out[ob + i] = out[ob + i] + a * inp[vb + i] }
                }
            }
        }
    }
}

void zk_attention_back(floats dinp, int odi, floats dpreatt, int odpa, floats datt, int oda, floats dout, int odo, floats inp, int oi, floats att, int oa, int B, int T, int C, int NH) {
    C3 = C * 3
    hs = C / NH
    scale = 1.0 / sqrt(hs)
    for (b = 0; b < B; b++) {
        for (t = 0; t < T; t++) {
            for (h = 0; h < NH; h++) {
                ab = oa + b * NH * T * T + h * T * T + t * T
                dab = oda + b * NH * T * T + h * T * T + t * T
                dpb = odpa + b * NH * T * T + h * T * T + t * T
                q = oi + b * T * C3 + t * C3 + h * hs
                dq = odi + b * T * C3 + t * C3 + h * hs
                go = odo + b * T * C + t * C + h * hs
                for (t2 = 0; t2 <= t; t2++) {
                    vb = oi + b * T * C3 + t2 * C3 + h * hs + C * 2
                    dvb = odi + b * T * C3 + t2 * C3 + h * hs + C * 2
                    a = att[ab + t2]
                    for (i = 0; i < hs; i++) {
                        datt[dab + t2] = datt[dab + t2] + inp[vb + i] * dout[go + i]
                        dinp[dvb + i] = dinp[dvb + i] + a * dout[go + i]
                    }
                }
                for (t2 = 0; t2 <= t; t2++) {
                    for (t3 = 0; t3 <= t; t3++) {
                        ind = 0.0
                        if (t2 == t3) { ind = 1.0 }
                        dpreatt[dpb + t3] = dpreatt[dpb + t3] + att[ab + t2] * (ind - att[ab + t3]) * datt[dab + t2]
                    }
                }
                for (t2 = 0; t2 <= t; t2++) {
                    kb = oi + b * T * C3 + t2 * C3 + h * hs + C
                    dkb = odi + b * T * C3 + t2 * C3 + h * hs + C
                    g = dpreatt[dpb + t2] * scale
                    for (i = 0; i < hs; i++) {
                        dinp[dq + i] = dinp[dq + i] + inp[kb + i] * g
                        dinp[dkb + i] = dinp[dkb + i] + inp[q + i] * g
                    }
                }
            }
        }
    }
}

void zk_gelu(floats out, int oo, floats inp, int oi, int N) {
    s = 0.7978845608028654
    for (i = 0; i < N; i++) {
        x = inp[oi + i]
        out[oo + i] = 0.5 * x * (1.0 + tanh(s * (x + 0.044715 * x * x * x)))
    }
}

void zk_gelu_back(floats dinp, int odi, floats inp, int oi, floats dout, int odo, int N) {
    s = 0.7978845608028654
    for (i = 0; i < N; i++) {
        x = inp[oi + i]
        th = tanh(s * (x + 0.044715 * x * x * x))
        sech2 = 1.0 - th * th
        g = 0.5 * (1.0 + th) + x * 0.5 * sech2 * s * (1.0 + 3.0 * 0.044715 * x * x)
        dinp[odi + i] = dinp[odi + i] + g * dout[odo + i]
    }
}

void zk_tanh(floats out, int oo, floats inp, int oi, int N) {
    for (i = 0; i < N; i++) { out[oo + i] = tanh(inp[oi + i]) }
}

void zk_tanh_back(floats dinp, int odi, floats out, int oo, floats dout, int odo, int N) {
    for (i = 0; i < N; i++) {
        y = out[oo + i]
        dinp[odi + i] = dinp[odi + i] + (1.0 - y * y) * dout[odo + i]
    }
}

void zk_add(floats out, int oo, floats a, int oa, floats b, int ob, int N) {
    for (i = 0; i < N; i++) { out[oo + i] = a[oa + i] + b[ob + i] }
}

void zk_add_back(floats da, int oda, floats db, int odb, floats dout, int odo, int N) {
    for (i = 0; i < N; i++) {
        g = dout[odo + i]
        da[oda + i] = da[oda + i] + g
        db[odb + i] = db[odb + i] + g
    }
}

// token + position embeddings
void zk_embed(floats out, int oo, ints ids, floats p, int owte, int owpe, int B, int T, int C) {
    for (b = 0; b < B; b++) {
        for (t = 0; t < T; t++) {
            ix = ids[b * T + t]
            for (i = 0; i < C; i++) { out[oo + (b * T + t) * C + i] = p[owte + ix * C + i] + p[owpe + t * C + i] }
        }
    }
}

void zk_embed_back(floats dp, int owte, int owpe, floats dout, int odo, ints ids, int B, int T, int C) {
    for (b = 0; b < B; b++) {
        for (t = 0; t < T; t++) {
            ix = ids[b * T + t]
            for (i = 0; i < C; i++) {
                g = dout[odo + (b * T + t) * C + i]
                dp[owte + ix * C + i] = dp[owte + ix * C + i] + g
                dp[owpe + t * C + i] = dp[owpe + t * C + i] + g
            }
        }
    }
}

void zk_softmax(floats probs, int op, floats logits, int ol, int N, int V) {
    for (n = 0; n < N; n++) {
        mx = -1000000000.0
        for (i = 0; i < V; i++) {
            if (logits[ol + n * V + i] > mx) { mx = logits[ol + n * V + i] }
        }
        sum = 0.0
        for (i = 0; i < V; i++) {
            e = exp(logits[ol + n * V + i] - mx)
            probs[op + n * V + i] = e
            sum = sum + e
        }
        for (i = 0; i < V; i++) { probs[op + n * V + i] = probs[op + n * V + i] / sum }
    }
}

// mean cross-entropy loss of the targets
float zk_loss(floats probs, int op, ints targets, int N, int V) {
    total = 0.0
    for (n = 0; n < N; n++) {
        pr = probs[op + n * V + targets[n]]
        if (pr < 0.0000000001) { pr = 0.0000000001 }
        total = total - ln(pr)
    }
    return total / N
}

void zk_loss_back(floats dlogits, int odl, floats probs, int op, ints targets, int N, int V) {
    dl = 1.0 / N
    for (n = 0; n < N; n++) {
        y = targets[n]
        for (i = 0; i < V; i++) {
            ind = 0.0
            if (i == y) { ind = 1.0 }
            dlogits[odl + n * V + i] = dlogits[odl + n * V + i] + (probs[op + n * V + i] - ind) * dl
        }
    }
}

// mean squared error (regression)
float zk_mse(floats out, int oo, floats y, ints rows, int N, int D) {
    total = 0.0
    for (n = 0; n < N; n++) {
        for (j = 0; j < D; j++) {
            e = out[oo + n * D + j] - y[rows[n] * D + j]
            total = total + e * e
        }
    }
    return total / (N * D)
}

void zk_mse_back(floats dout, int odo, floats out, int oo, floats y, ints rows, int N, int D) {
    for (n = 0; n < N; n++) {
        for (j = 0; j < D; j++) {
            dout[odo + n * D + j] = 2.0 * (out[oo + n * D + j] - y[rows[n] * D + j]) / (N * D)
        }
    }
}

// keep gradients from exploding: scale them so their total size is at most maxnorm
void zk_clip(floats g, int n, float maxnorm) {
    s = 0.0
    for (i = 0; i < n; i++) { s = s + g[i] * g[i] }
    s = sqrt(s)
    if (s > maxnorm) {
        k = maxnorm / s
        for (i = 0; i < n; i++) { g[i] = g[i] * k }
    }
}

// AdamW optimizer step (bc1 = beta1^t, bc2 = beta2^t)
void zk_adamw(floats p, floats g, floats m, floats v, int n, float lr, float wd, float bc1, float bc2) {
    b1 = 0.9
    b2 = 0.999
    for (i = 0; i < n; i++) {
        gi = g[i]
        m[i] = b1 * m[i] + (1.0 - b1) * gi
        v[i] = b2 * v[i] + (1.0 - b2) * gi * gi
        mh = m[i] / (1.0 - bc1)
        vh = v[i] / (1.0 - bc2)
        p[i] = p[i] - lr * (mh / (sqrt(vh) + 0.00000001) + wd * p[i])
    }
}

// random normal init
void zk_init(floats p, int o, int n, float scale) {
    for (i = 0; i < n; i++) { p[o + i] = randn() * scale }
}

void zk_fill(floats p, int o, int n, float value) {
    for (i = 0; i < n; i++) { p[o + i] = value }
}

// shuffled order 0..n-1 (Fisher-Yates)
void zk_shuffle(ints order, int n) {
    for (i = 0; i < n; i++) { order[i] = i }
    for (i = n - 1; i > 0; i--) {
        j = int(rand() * (i + 1))
        if (j > i) { j = i }
        t = order[i]
        order[i] = order[j]
        order[j] = t
    }
}

// pick the next token from a probability row (temperature: lower = safer)
int zk_sample(floats logits, int ol, int V, float temperature, ints banned) {
    temp = temperature
    if (temp < 0.01) { temp = 0.01 }
    mx = -1000000000.0
    for (i = 0; i < V; i++) {
        if (banned[i] == 0 && logits[ol + i] > mx) { mx = logits[ol + i] }
    }
    sum = 0.0
    for (i = 0; i < V; i++) {
        if (banned[i] == 0) { sum = sum + exp((logits[ol + i] - mx) / temp) }
    }
    r = rand() * sum
    acc = 0.0
    last = 0
    for (i = 0; i < V; i++) {
        if (banned[i] == 0) {
            acc = acc + exp((logits[ol + i] - mx) / temp)
            last = i
            if (acc >= r) { return i }
        }
    }
    return last
}

// copy a window of tokens: inp = data[s .. s+T), targets = data[s+1 .. s+T+1)
void zk_window(ints inp, ints targets, int at, ints data, int s, int T) {
    for (t = 0; t < T; t++) {
        inp[at + t] = data[s + t]
        targets[at + t] = data[s + t + 1]
    }
}
#import { platform }
// =====================================================================
//  zai — beginner friendly AI library, written in ZL
//
//    m = zai.createmodel("isim", "auto")          // sayı / sınıf modeli
//    zai.train(m, x, y, 1000)                     // x: sayılar, y: sayı veya etiket
//    zai.predict(m, 10)
//
//    gpt = zai.createmodel("yazar", "llm")        // küçük GPT (transformer)
//    zai.trainllm(gpt, "metin.txt", 500)          // dosyadan eğit
//    zai.generate(gpt, "Bir varmış", 200)
//    zai.chat(gpt, "Merhaba!", "Sen kibar bir asistansın.")
//
//    zai.hf.search("turkish")                     // Hugging Face'te veri ara
//    dosya = zai.hf.text("kullanici/veri", 2000)  // satırları indir -> dosya
//
//  Training always shuffles the data: every step uses a new random batch.
// =====================================================================

// ---------------------------------------------------------------------
//  GPT: a small transformer language model
// ---------------------------------------------------------------------
module ZaiGPT {
    __construct__(self, name) {
        self.name = name
        self.type = "llm"
        self.V = 0
        self.T = 64
        self.C = 64
        self.L = 2
        self.NH = 4
        self.batch = 8
        self.steps = 0
        self.built = false
        self.tok = None
        self.lr = 0.003
        self.history = ""
        self.system = ""
    }

    // change the size before training: context (tokens), dim, layers, heads
    void config(self, context = 64, dim = 64, layers = 2, heads = 4, batch = 8) {
        if (self.built) {
            log("[zai] config must be set before the first training")
            return
        }
        if (dim % heads != 0) {
            log("[zai] dim must be divisible by heads, keeping ", self.C, "/", self.NH)
            return
        }
        self.T = context
        self.C = dim
        self.L = layers
        self.NH = heads
        self.batch = batch
    }

    int nparams(self) {
        int V = self.V
        int C = self.C
        return V * C + self.T * C + self.L * (12 * C * C + 13 * C) + 2 * C
    }

    // where layer l's weights start
    int layer_base(self, l) {
        int C = self.C
        return self.V * C + self.T * C + l * (12 * C * C + 13 * C)
    }

    // offsets of all activations for a batch of B rows of T tokens
    ints layout(self, B, T) {
        int C = self.C
        int V = self.V
        int NH = self.NH
        int L = self.L
        int BT = B * T
        ao = ints(L * 16 + 8)
        int w = 0
        ao[L * 16] = w
        w = w + BT * C
        for (l = 0; l < L; l++) {
            int k = l * 16
            ao[k] = w
            w = w + BT * C
            ao[k + 1] = w
            w = w + BT
            ao[k + 2] = w
            w = w + BT
            ao[k + 3] = w
            w = w + BT * 3 * C
            ao[k + 4] = w
            w = w + BT * C
            ao[k + 5] = w
            w = w + B * NH * T * T
            ao[k + 6] = w
            w = w + B * NH * T * T
            ao[k + 7] = w
            w = w + BT * C
            ao[k + 8] = w
            w = w + BT * C
            ao[k + 9] = w
            w = w + BT * C
            ao[k + 10] = w
            w = w + BT
            ao[k + 11] = w
            w = w + BT
            ao[k + 12] = w
            w = w + BT * 4 * C
            ao[k + 13] = w
            w = w + BT * 4 * C
            ao[k + 14] = w
            w = w + BT * C
            ao[k + 15] = w
            w = w + BT * C
        }
        int g = L * 16
        ao[g + 1] = w
        w = w + BT * C
        ao[g + 2] = w
        w = w + BT
        ao[g + 3] = w
        w = w + BT
        ao[g + 4] = w
        w = w + BT * V
        ao[g + 5] = w
        w = w + BT * V
        ao[g + 6] = w
        return ao
    }

    void build(self, tok) {
        self.tok = tok
        self.V = tok.size()
        int n = self.nparams()
        int C = self.C
        p = floats(n)
        zk_init(p, 0, n, 0.02)
        for (l = 0; l < self.L; l++) {
            int b = self.layer_base(l)
            zk_fill(p, b, C, 1.0)
            zk_fill(p, b + C, C, 0.0)
            zk_fill(p, b + 7 * C + 4 * C * C, C, 1.0)
            zk_fill(p, b + 8 * C + 4 * C * C, C, 0.0)
        }
        int lnf = self.layer_base(self.L)
        zk_fill(p, lnf, C, 1.0)
        zk_fill(p, lnf + C, C, 0.0)
        self.p = p
        self.alloc_training()
        self.built = true
        log("[zai] GPT '", self.name, "' built: ", n, " parameters, ", self.L, " layers, dim ", C, ", ", self.NH, " heads, context ", self.T, " tokens, vocabulary ", self.V)
    }

    void alloc_training(self) {
        int n = self.nparams()
        self.g = floats(n)
        self.m = floats(n)
        self.v = floats(n)
        self.bc1 = 1.0
        self.bc2 = 1.0
        ints ao = self.layout(self.batch, self.T)
        int total = ao[self.L * 16 + 6]
        self.acts = floats(total)
        self.dacts = floats(total)
        ints ai = self.layout(1, self.T)
        self.iacts = floats(ai[self.L * 16 + 6])
    }

    // run the network; returns the loss when targets are given
    float forward(self, acts, inp, targets, B, T, want_loss) {
        floats a = acts
        ints ids = inp
        floats p = self.p
        int C = self.C
        int V = self.V
        int L = self.L
        int NH = self.NH
        int BT = B * T
        ints ao = self.layout(B, T)
        int g = L * 16
        zk_embed(a, ao[g], ids, p, 0, V * C, B, T, C)
        int res = ao[g]
        for (l = 0; l < L; l++) {
            int k = l * 16
            int pb = self.layer_base(l)
            zk_layernorm(a, ao[k], a, ao[k + 1], a, ao[k + 2], a, res, p, pb, pb + C, BT, C)
            zk_matmul(a, ao[k + 3], a, ao[k], p, pb + 2 * C, pb + 2 * C + 3 * C * C, true, BT, C, 3 * C)
            zk_attention(a, ao[k + 4], a, ao[k + 5], a, ao[k + 6], a, ao[k + 3], B, T, C, NH)
            zk_matmul(a, ao[k + 7], a, ao[k + 4], p, pb + 5 * C + 3 * C * C, pb + 5 * C + 4 * C * C, true, BT, C, C)
            zk_add(a, ao[k + 8], a, res, a, ao[k + 7], BT * C)
            zk_layernorm(a, ao[k + 9], a, ao[k + 10], a, ao[k + 11], a, ao[k + 8], p, pb + 6 * C + 4 * C * C, pb + 7 * C + 4 * C * C, BT, C)
            zk_matmul(a, ao[k + 12], a, ao[k + 9], p, pb + 8 * C + 4 * C * C, pb + 8 * C + 8 * C * C, true, BT, C, 4 * C)
            zk_gelu(a, ao[k + 13], a, ao[k + 12], BT * 4 * C)
            zk_matmul(a, ao[k + 14], a, ao[k + 13], p, pb + 12 * C + 8 * C * C, pb + 12 * C + 12 * C * C, true, BT, 4 * C, C)
            zk_add(a, ao[k + 15], a, ao[k + 8], a, ao[k + 14], BT * C)
            res = ao[k + 15]
        }
        int lnf = self.layer_base(L)
        zk_layernorm(a, ao[g + 1], a, ao[g + 2], a, ao[g + 3], a, res, p, lnf, lnf + C, BT, C)
        zk_matmul(a, ao[g + 4], a, ao[g + 1], p, 0, 0, false, BT, C, V)
        if (!want_loss) { return 0.0 }
        zk_softmax(a, ao[g + 5], a, ao[g + 4], BT, V)
        ints tg = targets
        return zk_loss(a, ao[g + 5], tg, BT, V)
    }

    void backward(self, inp, targets, B, T) {
        floats a = self.acts
        floats d = self.dacts
        floats p = self.p
        floats dp = self.g
        ints ids = inp
        ints tg = targets
        int C = self.C
        int V = self.V
        int L = self.L
        int NH = self.NH
        int BT = B * T
        ints ao = self.layout(B, T)
        int g = L * 16
        zk_zero(d, 0, len(d))
        zk_zero(dp, 0, len(dp))
        zk_loss_back(d, ao[g + 4], a, ao[g + 5], tg, BT, V)
        zk_matmul_back(d, ao[g + 1], dp, 0, 0, false, d, ao[g + 4], a, ao[g + 1], p, 0, BT, C, V)
        int last = ao[g]
        if (L > 0) { last = ao[(L - 1) * 16 + 15] }
        int lnf = self.layer_base(L)
        zk_layernorm_back(d, last, dp, lnf, lnf + C, d, ao[g + 1], a, last, p, lnf, a, ao[g + 2], a, ao[g + 3], BT, C)
        for (l = L - 1; l >= 0; l--) {
            int k = l * 16
            int pb = self.layer_base(l)
            int res = ao[g]
            if (l > 0) { res = ao[(l - 1) * 16 + 15] }
            zk_add_back(d, ao[k + 8], d, ao[k + 14], d, ao[k + 15], BT * C)
            zk_matmul_back(d, ao[k + 13], dp, pb + 12 * C + 8 * C * C, pb + 12 * C + 12 * C * C, true, d, ao[k + 14], a, ao[k + 13], p, pb + 12 * C + 8 * C * C, BT, 4 * C, C)
            zk_gelu_back(d, ao[k + 12], a, ao[k + 12], d, ao[k + 13], BT * 4 * C)
            zk_matmul_back(d, ao[k + 9], dp, pb + 8 * C + 4 * C * C, pb + 8 * C + 8 * C * C, true, d, ao[k + 12], a, ao[k + 9], p, pb + 8 * C + 4 * C * C, BT, C, 4 * C)
            zk_layernorm_back(d, ao[k + 8], dp, pb + 6 * C + 4 * C * C, pb + 7 * C + 4 * C * C, d, ao[k + 9], a, ao[k + 8], p, pb + 6 * C + 4 * C * C, a, ao[k + 10], a, ao[k + 11], BT, C)
            zk_add_back(d, res, d, ao[k + 7], d, ao[k + 8], BT * C)
            zk_matmul_back(d, ao[k + 4], dp, pb + 5 * C + 3 * C * C, pb + 5 * C + 4 * C * C, true, d, ao[k + 7], a, ao[k + 4], p, pb + 5 * C + 3 * C * C, BT, C, C)
            zk_attention_back(d, ao[k + 3], d, ao[k + 5], d, ao[k + 6], d, ao[k + 4], a, ao[k + 3], a, ao[k + 6], B, T, C, NH)
            zk_matmul_back(d, ao[k], dp, pb + 2 * C, pb + 2 * C + 3 * C * C, true, d, ao[k + 3], a, ao[k], p, pb + 2 * C, BT, C, 3 * C)
            zk_layernorm_back(d, res, dp, pb, pb + C, d, ao[k], a, res, p, pb, a, ao[k + 1], a, ao[k + 2], BT, C)
        }
        zk_embed_back(dp, 0, V * C, d, ao[g], ids, B, T, C)
    }

    // train on a file; the data is shuffled: every step takes a new random batch
    float trainfile(self, path, steps = 500, tok = None, vocab = 512) {
        if (!f.exists(path)) {
            log("[zai] file not found: ", path)
            return -1.0
        }
        text = f.read(path)
        if (!self.built) {
            if (tok == None) {
                tok = ZaiTokenizer()
                tok.add_special("<|system|>")
                tok.add_special("<|user|>")
                tok.add_special("<|assistant|>")
                tok.add_special("<|end|>")
                tok.train(text, vocab)
            }
            self.build(tok)
        }
        ints data = self.tok.encode(text)
        int T = self.T
        int B = self.batch
        int n = len(data)
        if (n < T + 2) {
            log("[zai] the file is too short: it needs at least ", T + 2, " tokens, it has ", n)
            return -1.0
        }
        int starts = n - T - 1
        order = ints(starts)
        zk_shuffle(order, starts)
        int pos = 0
        inp = ints(B * T)
        tg = ints(B * T)
        floats p = self.p
        floats g = self.g
        floats m = self.m
        floats v = self.v
        int np = len(p)
        float loss = 0.0
        float avg = 0.0
        int every = steps / 10
        if (every < 1) { every = 1 }
        log("[zai] training '", self.name, "' on ", n, " tokens for ", steps, " steps (batch ", B, " x ", T, ")")
        for (s = 1; s <= steps; s++) {
            for (b = 0; b < B; b++) {
                if (pos >= starts) {
                    zk_shuffle(order, starts)
                    pos = 0
                }
                zk_window(inp, tg, b * T, data, order[pos], T)
                pos += 1
            }
            loss = self.forward(self.acts, inp, tg, B, T, true)
            self.backward(inp, tg, B, T)
            zk_clip(g, np, 1.0)
            self.steps = self.steps + 1
            self.bc1 = self.bc1 * 0.9
            self.bc2 = self.bc2 * 0.999
            float lr = self.lr
            if (s < 20) { lr = lr * s / 20 }
            zk_adamw(p, g, m, v, np, lr, 0.0, self.bc1, self.bc2)
            avg = avg + loss
            if (s % every == 0 || s == steps) {
                int cnt = every
                if (s % every != 0) { cnt = s % every }
                log("[zai] step ", s, "/", steps, "  loss: ", avg / cnt)
                avg = 0.0
            }
        }
        return loss
    }

    // continue a text; stops early at <|end|>
    string generate(self, prompt = "", length = 200, temperature = 0.8) {
        if (!self.built) {
            log("[zai] train the model first (zai.trainllm)")
            return ""
        }
        ints start = self.tok.encode(prompt)
        int T = self.T
        int V = self.V
        int n0 = len(start)
        ids = ints(n0 + length)
        for (i = 0; i < n0; i++) { ids[i] = start[i] }
        int n = n0
        window = ints(T)
        banned = ints(V)
        int stop = self.tok.id("<|end|>")
        for (k = 0; k < len(self.tok.specials); k++) {
            int sid = self.tok.id(self.tok.specials[k])
            if (sid >= 0 && sid != stop) { banned[sid] = 1 }
        }
        float temp = temperature
        int L = self.L
        for (step = 0; step < length; step++) {
            int from = n - T
            if (from < 0) { from = 0 }
            int cnt = n - from
            if (cnt < 1) {
                window[0] = 0
                cnt = 1
            } else {
                for (i = 0; i < cnt; i++) { window[i] = ids[from + i] }
            }
            self.forward(self.iacts, window, window, 1, cnt, false)
            floats a = self.iacts
            ints ao = self.layout(1, cnt)
            int next = zk_sample(a, ao[L * 16 + 4] + (cnt - 1) * V, V, temp, banned)
            if (next == stop) { break }
            ids[n] = next
            n += 1
        }
        out = ints(n - n0)
        for (i = n0; i < n; i++) { out[i - n0] = ids[i] }
        return prompt + self.tok.decode(out)
    }

    // chat with the chat format the model was trained on
    string chat(self, message, system = "") {
        sys = system
        if (sys == "") { sys = self.system }
        prompt = ""
        if (self.history == "" && sys != "") { prompt = "<|system|>" + sys + "<|end|>\n" }
        prompt = self.history + prompt + "<|user|>" + message + "<|end|>\n<|assistant|>"
        full = self.generate(prompt, 200, 0.7)
        reply = replace(full, prompt, "")
        self.history = prompt + reply + "<|end|>\n"
        return reply
    }

    void reset(self) { self.history = "" }

    void save(self, path) {
        if (!self.built) {
            log("[zai] nothing to save: the model is not trained yet")
            return
        }
        ints tk = self.tok.pack()
        floats p = self.p
        int np = len(p)
        int nt = len(tk)
        out = floats(10 + nt + np)
        out[0] = 5161.0
        out[1] = 1.0
        out[2] = self.T
        out[3] = self.C
        out[4] = self.L
        out[5] = self.NH
        out[6] = self.steps
        out[7] = nt
        out[8] = np
        out[9] = self.batch
        for (i = 0; i < nt; i++) { out[10 + i] = tk[i] }
        for (i = 0; i < np; i++) { out[10 + nt + i] = p[i] }
        f.savearray(path, out)
        log("[zai] saved: ", path)
    }

    void load_from(self, data) {
        floats q = data
        self.T = int(q[2])
        self.C = int(q[3])
        self.L = int(q[4])
        self.NH = int(q[5])
        self.steps = int(q[6])
        int nt = int(q[7])
        int np = int(q[8])
        self.batch = int(q[9])
        tk = ints(nt)
        for (i = 0; i < nt; i++) { tk[i] = int(q[10 + i]) }
        tok = ZaiTokenizer()
        tok.unpack(tk)
        self.tok = tok
        self.V = tok.size()
        p = floats(np)
        for (i = 0; i < np; i++) { p[i] = q[10 + nt + i] }
        self.p = p
        self.alloc_training()
        self.built = true
    }

    void info(self) {
        log("--- zai model: ", self.name, " ---")
        log(" type: llm (GPT transformer)")
        if (!self.built) {
            log(" not trained yet")
            return
        }
        log(" parameters: ", self.nparams())
        log(" layers: ", self.L, ", dim: ", self.C, ", heads: ", self.NH, ", context: ", self.T, " tokens")
        log(" vocabulary: ", self.V, " tokens, trained steps: ", self.steps)
    }
}

// ---------------------------------------------------------------------
//  Classic models: numbers in, numbers or labels out
// ---------------------------------------------------------------------

// rows of x / y -> flat floats (each sample has D values)
module ZaiNet {
    __construct__(self, name, kind) {
        self.name = name
        self.type = kind
        self.built = false
        self.classify = false
        self.labels = []
        self.steps = 0
    }

    int width(self, item) {
        if (typeof(item) == "array") { return len(item) }
        return 1
    }

    floats flatten(self, rows, D) {
        int N = len(rows)
        out = floats(N * D)
        for (n = 0; n < N; n++) {
            r = rows[n]
            if (typeof(r) == "array") {
                for (j = 0; j < D; j++) { out[n * D + j] = float(r[j]) }
            } else {
                out[n * D] = float(r)
            }
        }
        return out
    }

    void build(self, D_in, D_out) {
        self.D_in = D_in
        self.D_out = D_out
        sizes = [D_in, D_out]
        if (self.type == "nn") { sizes = [D_in, 32, 32, D_out] }
        self.sizes = sizes
        int total = 0
        for (k = 0; k + 1 < len(sizes); k++) { total = total + sizes[k] * sizes[k + 1] + sizes[k + 1] }
        p = floats(total)
        int o = 0
        for (k = 0; k + 1 < len(sizes); k++) {
            int a = sizes[k]
            int b = sizes[k + 1]
            zk_init(p, o, a * b, sqrt(1.0 / a))
            o = o + a * b + b
        }
        self.p = p
        self.g = floats(total)
        self.m = floats(total)
        self.v = floats(total)
        self.bc1 = 1.0
        self.bc2 = 1.0
        self.built = true
        log("[zai] '", self.name, "' built: ", D_in, " inputs -> ", D_out, " outputs, ", total, " parameters (", self.type, ")")
    }

    // run a batch; acts holds every layer output one after another
    void forward(self, acts, B) {
        floats a = acts
        floats p = self.p
        sizes = self.sizes
        int o = 0
        int at = 0
        int nl = len(sizes) - 1
        for (k = 0; k < nl; k++) {
            int ni = sizes[k]
            int no = sizes[k + 1]
            int nx = at + B * ni
            zk_matmul(a, nx, a, at, p, o, o + ni * no, true, B, ni, no)
            if (k + 1 < nl) { zk_tanh(a, nx, a, nx, B * no) }
            at = nx
            o = o + ni * no + no
        }
    }

    int acts_size(self, B) {
        sizes = self.sizes
        int t = 0
        for (k = 0; k < len(sizes); k++) { t = t + B * sizes[k] }
        return t
    }

    int out_offset(self, B) {
        sizes = self.sizes
        int t = 0
        for (k = 0; k + 1 < len(sizes); k++) { t = t + B * sizes[k] }
        return t
    }

    void backward(self, acts, dacts, B) {
        floats a = acts
        floats d = dacts
        floats p = self.p
        floats dp = self.g
        sizes = self.sizes
        int nl = len(sizes) - 1
        zk_zero(dp, 0, len(dp))
        int o = len(p)
        int at = self.out_offset(B)
        for (k = nl - 1; k >= 0; k--) {
            int ni = sizes[k]
            int no = sizes[k + 1]
            int prev = at - B * ni
            o = o - ni * no - no
            if (k + 1 < nl) {
                // undo tanh in place: d *= (1 - y^2)
                tmp = floats(B * no)
                zk_tanh_back(tmp, 0, a, at, d, at, B * no)
                for (i = 0; i < B * no; i++) { d[at + i] = tmp[i] }
            }
            zk_zero(d, prev, B * ni)
            zk_matmul_back(d, prev, dp, o, o + ni * no, true, d, at, a, prev, p, o, B, ni, no)
            at = prev
        }
    }

    float train(self, x, y, steps = 1000) {
        int N = len(x)
        if (N == 0 || N != len(y)) {
            log("[zai] train: x and y need the same number of items")
            return -1.0
        }
        int D_in = self.width(x[0])
        bool cls = typeof(y[0]) == "string"
        if (!self.built) {
            self.classify = cls
            if (cls) {
                for (i = 0; i < N; i++) {
                    found = false
                    for (j = 0; j < len(self.labels); j++) {
                        if (self.labels[j] == y[i]) { found = true }
                    }
                    if (!found) { self.labels.add(y[i]) }
                }
                self.build(D_in, len(self.labels))
            } else {
                self.build(D_in, self.width(y[0]))
            }
        }
        int D_out = self.D_out
        floats X = self.flatten(x, D_in)
        // normalize inputs (and outputs for regression) so training is stable
        if (self.steps == 0) {
            self.xm = floats(D_in)
            self.xs = floats(D_in)
            zk_stats(X, N, D_in, self.xm, self.xs)
        }
        zk_normalize(X, N, D_in, self.xm, self.xs)
        Y = floats(N * D_out)
        labels = ints(N)
        if (cls) {
            for (i = 0; i < N; i++) {
                for (j = 0; j < len(self.labels); j++) {
                    if (self.labels[j] == y[i]) { labels[i] = j }
                }
            }
        } else {
            Y = self.flatten(y, D_out)
            if (self.steps == 0) {
                self.ym = floats(D_out)
                self.ys = floats(D_out)
                zk_stats(Y, N, D_out, self.ym, self.ys)
            }
            zk_normalize(Y, N, D_out, self.ym, self.ys)
        }
        int B = 32
        if (N < B) { B = N }
        acts = floats(self.acts_size(B))
        dacts = floats(self.acts_size(B))
        floats a = acts
        floats d = dacts
        order = ints(N)
        zk_shuffle(order, N)
        rows = ints(B)
        int pos = 0
        int at = self.out_offset(B)
        floats p = self.p
        floats g = self.g
        floats m = self.m
        floats v = self.v
        int np = len(p)
        float lr = 0.01
        if (self.type == "linear") { lr = 0.05 }
        float loss = 0.0
        int every = steps / 10
        if (every < 1) { every = 1 }
        for (s = 1; s <= steps; s++) {
            // a new shuffled batch every step
            for (b = 0; b < B; b++) {
                if (pos >= N) {
                    zk_shuffle(order, N)
                    pos = 0
                }
                rows[b] = order[pos]
                pos += 1
            }
            zk_gather(a, 0, X, rows, B, D_in)
            self.forward(acts, B)
            if (cls) {
                zk_softmax(d, at, a, at, B, D_out)
                tg = ints(B)
                for (b = 0; b < B; b++) { tg[b] = labels[rows[b]] }
                loss = zk_loss(d, at, tg, B, D_out)
                floats probs = copy(d)
                zk_zero(d, at, B * D_out)
                zk_loss_back(d, at, probs, at, tg, B, D_out)
            } else {
                loss = zk_mse(a, at, Y, rows, B, D_out)
                zk_mse_back(d, at, a, at, Y, rows, B, D_out)
            }
            self.backward(acts, dacts, B)
            self.steps = self.steps + 1
            self.bc1 = self.bc1 * 0.9
            self.bc2 = self.bc2 * 0.999
            zk_adamw(p, g, m, v, np, lr, 0.0, self.bc1, self.bc2)
            if (s % every == 0 || s == steps) { log("[zai] step ", s, "/", steps, "  loss: ", loss) }
        }
        return loss
    }

    any predict_one(self, item) {
        int D_in = self.D_in
        int D_out = self.D_out
        one = [item]
        floats X = self.flatten(one, D_in)
        zk_normalize(X, 1, D_in, self.xm, self.xs)
        acts = floats(self.acts_size(1))
        floats a = acts
        for (j = 0; j < D_in; j++) { a[j] = X[j] }
        self.forward(acts, 1)
        int at = self.out_offset(1)
        if (self.classify) {
            int best = 0
            for (j = 1; j < D_out; j++) {
                if (a[at + j] > a[at + best]) { best = j }
            }
            return self.labels[best]
        }
        floats ym = self.ym
        floats ys = self.ys
        if (D_out == 1) { return a[at] * ys[0] + ym[0] }
        out = []
        for (j = 0; j < D_out; j++) { out.add(a[at + j] * ys[j] + ym[j]) }
        return out
    }

    any predict(self, x) {
        if (!self.built) {
            log("[zai] train the model first (zai.train)")
            return None
        }
        if (typeof(x) == "array") {
            many = false
            if (len(x) > 0 && typeof(x[0]) == "array") { many = true }
            if (self.D_in == 1 && len(x) != 1) { many = true }
            if (many) {
                out = []
                for (item in x) { out.add(self.predict_one(item)) }
                return out
            }
        }
        return self.predict_one(x)
    }

    void info(self) {
        log("--- zai model: ", self.name, " ---")
        log(" type: ", self.type)
        if (!self.built) {
            log(" not trained yet")
            return
        }
        log(" inputs: ", self.D_in, ", outputs: ", self.D_out, ", parameters: ", len(self.p), ", trained steps: ", self.steps)
        if (self.classify) { log(" classes: ", self.labels) }
    }
}

void zk_stats(floats X, int N, int D, floats mean, floats sd) {
    for (j = 0; j < D; j++) {
        m = 0.0
        for (n = 0; n < N; n++) { m = m + X[n * D + j] }
        m = m / N
        v = 0.0
        for (n = 0; n < N; n++) {
            e = X[n * D + j] - m
            v = v + e * e
        }
        s = sqrt(v / N)
        if (s < 0.000001) { s = 1.0 }
        mean[j] = m
        sd[j] = s
    }
}

void zk_normalize(floats X, int N, int D, floats mean, floats sd) {
    for (n = 0; n < N; n++) {
        for (j = 0; j < D; j++) { X[n * D + j] = (X[n * D + j] - mean[j]) / sd[j] }
    }
}

void zk_gather(floats out, int oo, floats X, ints rows, int B, int D) {
    for (b = 0; b < B; b++) {
        for (j = 0; j < D; j++) { out[oo + b * D + j] = X[rows[b] * D + j] }
    }
}

// ---------------------------------------------------------------------
//  Hugging Face: search, list files, download, fetch text rows
// ---------------------------------------------------------------------
module ZaiHF {
    __construct__(self) {
        self.folder = zargv_home() + "/.zl/hf"
    }

    string curl(self, adres) {
        auth = ""
        token = __zargv_env("HF_TOKEN", "")
        if (token != "") { auth = " -H 'Authorization: Bearer " + token + "'" }
        return system.exec("curl -sL --max-time 60" + auth + " '" + adres + "'")
    }

    string unescape(self, s) {
        out = replace(s, "\\\"", "\"")
        out = replace(out, "\\n", "\n")
        out = replace(out, "\\t", "\t")
        out = replace(out, "\\/", "/")
        for (code in __re_find_all(out, "\\\\u[0-9a-fA-F]{4}")) {
            out = replace(out, code, chr(int("0x" + substr(code, 2))))
        }
        return replace(out, "\\\\", "\\")
    }

    // search datasets (or models with kind = "models"); returns a list of repo names
    array search(self, query, kind = "datasets", limit = 20) {
        q = replace(query, " ", "%20")
        body = self.curl("https://huggingface.co/api/" + kind + "?search=" + q + "&limit=" + string(limit))
        names = []
        for (m in __re_find_all(body, "\"id\":\"[^\"]+\"")) { names.add(substr(m, 6, len(m) - 1)) }
        if (len(names) == 0) { log("[zai] nothing found for '", query, "' (no internet, or no results)") }
        return names
    }

    // files of a repo
    array files(self, repo, kind = "datasets") {
        base = "https://huggingface.co/api/" + kind + "/" + repo + "/tree/main?recursive=true"
        if (kind == "models") { base = "https://huggingface.co/api/models/" + repo + "/tree/main?recursive=true" }
        body = self.curl(base)
        names = []
        for (m in __re_find_all(body, "\"type\":\"file\"[^}]*?\"path\":\"[^\"]+\"")) {
            found = __re_groups(m, "\"path\":\"([^\"]+)\"")
            if (len(found) > 0) { names.add(found[0]) }
        }
        if (len(names) == 0) { log("[zai] no files found in ", repo, " (check the name, or set HF_TOKEN for private repos)") }
        return names
    }

    // download one file; returns the local path
    string download(self, repo, file, kind = "datasets") {
        adres = "https://huggingface.co/datasets/" + repo + "/resolve/main/" + file
        if (kind == "models") { adres = "https://huggingface.co/" + repo + "/resolve/main/" + file }
        local = self.folder + "/" + replace(repo, "/", "__") + "/" + file
        f.mkdir(__re_replace(local, "/[^/]*$", ""))
        if (f.exists(local)) { return local }
        auth = ""
        token = __zargv_env("HF_TOKEN", "")
        if (token != "") { auth = " -H 'Authorization: Bearer " + token + "'" }
        system.exec("curl -sfL --max-time 600" + auth + " -o '" + local + "' '" + adres + "'")
        if (!f.exists(local)) {
            log("[zai] download failed: ", repo, "/", file)
            return ""
        }
        log("[zai] downloaded: ", local, " (", f.size(local), " bytes)")
        return local
    }

    // fetch text rows of any dataset (Hugging Face converts them for us),
    // save them into a .txt file and return its path -> ready for training
    string text(self, repo, rows = 1000, column = "", split = "train", config = "default") {
        local = self.folder + "/" + replace(repo, "/", "__") + "_" + split + "_" + string(rows) + ".txt"
        f.mkdir(self.folder)
        if (f.exists(local)) { return local }
        all = ""
        got = 0
        offset = 0
        while (got < rows) {
            n = rows - got
            if (n > 100) { n = 100 }
            adres = "https://datasets-server.huggingface.co/rows?dataset=" + repo + "&config=" + config + "&split=" + split + "&offset=" + string(offset) + "&length=" + string(n)
            body = self.curl(adres)
            parts = __re_split(body, "\"row_idx\":")
            if (len(parts) < 2) {
                if (got == 0) { log("[zai] could not read rows of ", repo, ": ", substr(body, 0, 200)) }
                break
            }
            for (k = 1; k < len(parts); k++) {
                row = parts[k]
                line = ""
                pattern = "\"[A-Za-z_0-9]+\":\"((?:[^\"\\\\]|\\\\.)*)\""
                if (column != "") { pattern = "\"" + column + "\":\"((?:[^\"\\\\]|\\\\.)*)\"" }
                for (field in __re_find_all(row, pattern)) {
                    value = __re_groups(field, pattern)
                    if (len(value) > 0) { line = line + self.unescape(value[0]) + "\n" }
                }
                all = all + line
                got += 1
            }
            offset = offset + n
        }
        if (got == 0) { return "" }
        f.write(local, all)
        log("[zai] saved ", got, " rows of ", repo, " -> ", local)
        return local
    }
}

string zargv_home() {
    return __zargv_env("HOME", ".")
}

// ---------------------------------------------------------------------
//  Ollama: talk to a real local LLM (needs Ollama running)
// ---------------------------------------------------------------------
module ZaiOllama {
    __construct__(self, name) {
        self.name = name
        self.type = "ollama"
        self.system = ""
    }

    string esc(self, s) {
        out = replace(s, "\\", "\\\\")
        out = replace(out, "\"", "\\\"")
        out = replace(out, "\n", "\\n")
        out = replace(out, "\t", "\\t")
        return replace(out, "'", "'\\''")
    }

    string ask(self, prompt, instructions = "") {
        sys = instructions
        if (sys == "") { sys = self.system }
        adres = __zargv_env("ZAI_OLLAMA_URL", "http://localhost:11434") + "/api/generate"
        body = "{\"model\":\"" + self.esc(self.name) + "\",\"prompt\":\"" + self.esc(prompt) + "\",\"system\":\"" + self.esc(sys) + "\",\"stream\":false}"
        answer = system.exec("curl -s --max-time 300 '" + adres + "' -d '" + body + "'")
        // WSL: Ollama may be running on Windows, which WSL reaches at the default gateway
        if (answer == "" && platform.wsl && __zargv_env("ZAI_OLLAMA_URL", "") == "") {
            host = __re_replace(__media_capture("ip route show default 2>/dev/null | awk '{print $3}'"), "\\s+", "")
            if (host != "") {
                adres = "http://" + host + ":11434/api/generate"
                answer = system.exec("curl -s --max-time 300 '" + adres + "' -d '" + body + "'")
            }
        }
        found = __re_groups(answer, "\"response\":\"((?:[^\"\\\\]|\\\\.)*)\"")
        if (len(found) == 0) {
            if (answer == "") {
                log("[zai] Ollama is not answering. Start it with: ollama serve")
                if (platform.wsl) { log("[zai] (Ollama on Windows: set OLLAMA_HOST=0.0.0.0 there so WSL can reach it)") }
            }
            else { log("[zai] Ollama: ", answer) }
            return ""
        }
        return zai.hf.unescape(found[0])
    }

    string generate(self, prompt = "", length = 200, temperature = 0.8) { return self.ask(prompt) }
    string chat(self, message, system = "") { return self.ask(message, system) }
    void info(self) { log("--- zai model: ", self.name, " (ollama) ---") }
}

// ---------------------------------------------------------------------
//  zai: the friendly front door
// ---------------------------------------------------------------------
module zai {
    __construct__(self) {
        self.model = None
        self.hf = ZaiHF()
    }

    // types: "auto", "linear", "nn", "llm" (GPT), "ollama"
    any createmodel(self, name, kind = "auto") {
        k = kind
        if (k == "gpt" || k == "transformer" || k == "dil") { k = "llm" }
        if (k == "llm") { return ZaiGPT(name) }
        if (k == "ollama") { return ZaiOllama(name) }
        if (k == "auto" || k == "linear" || k == "nn") { return ZaiNet(name, k) }
        log("[zai] unknown model type '", kind, "'. Choose: auto, linear, nn, llm, ollama")
        return ZaiNet(name, "auto")
    }

    any default_model(self) {
        if (self.model == None) { self.model = ZaiNet("default", "auto") }
        return self.model
    }

    // zai.train(x, y)  or  zai.train(model, x, y, steps)
    any train(self, a, b, c = None, d = None) {
        if (typeof(a) == "ZaiNet") {
            steps = 1000
            if (d != None) { steps = d }
            return self.train_net(a, b, c, steps)
        }
        steps = 1000
        if (c != None) { steps = c }
        return self.train_net(self.default_model(), a, b, steps)
    }

    // auto: try a straight line first, switch to a neural network when needed
    any train_net(self, m, x, y, steps) {
        if (m.type != "auto" || m.built) { return m.train(x, y, steps) }
        if (typeof(y[0]) != "string") {
            m.type = "linear"
            loss = m.train(x, y, steps)
            if (loss < 0.001) {
                log("[zai] the data is linear, a linear model is enough")
                return loss
            }
            log("[zai] the data is not linear, switching to a neural network (nn)")
            m.built = false
            m.steps = 0
        }
        m.type = "nn"
        return m.train(x, y, steps)
    }

    any predict(self, a, b = None) {
        if (typeof(a) == "ZaiNet") { return a.predict(b) }
        return self.default_model().predict(a)
    }

    // train a language model from a text file (chat files use <|user|> ... <|end|>)
    any trainllm(self, model, file, steps = 500, tokenizer = None) {
        if (typeof(model) != "ZaiGPT") {
            log("[zai] trainllm needs a model made with zai.createmodel(name, \"llm\")")
            return -1.0
        }
        return model.trainfile(file, steps, tokenizer)
    }

    any trainchat(self, model, file, steps = 500) { return self.trainllm(model, file, steps) }

    string generate(self, model, prompt = "", length = 200, temperature = 0.8) {
        return model.generate(prompt, length, temperature)
    }

    string chat(self, model, message, system = "") { return model.chat(message, system) }
    string ask(self, model, prompt) { return model.chat(prompt) }

    // tokenizers
    any tokenizer(self) {
        t = ZaiTokenizer()
        t.add_special("<|system|>")
        t.add_special("<|user|>")
        t.add_special("<|assistant|>")
        t.add_special("<|end|>")
        return t
    }

    any loadtokenizer(self, path) {
        t = ZaiTokenizer()
        t.unpack(f.loadarray(path))
        return t
    }

    void save(self, model, path) {
        if (typeof(model) == "ZaiGPT") {
            model.save(path)
            return
        }
        log("[zai] save works for llm models; numbers models are quick to retrain")
    }

    any load(self, path) {
        if (!f.exists(path)) {
            log("[zai] file not found: ", path)
            return None
        }
        data = f.loadarray(path)
        if (len(data) < 10 || data[0] != 5161.0) {
            log("[zai] not a zai model file: ", path)
            return None
        }
        m = ZaiGPT(path)
        m.load_from(data)
        log("[zai] loaded: ", path)
        return m
    }

    void info(self, model) { model.info() }
    void seed(self, n) { seed(n) }
}
)ZLZAI"},
  {"zargv",R"ZLZARGV(
// ---- internal library: zargv (command line + terminal) ----
// argv and argc are always available as globals: argv[0] = command, argv[1] = first argument.

module zargv {
    // read_terminal(3) -> 3. satir, read_terminal() -> butun girdi
    string read_terminal(self, line = None) { return __zargv_read_terminal(line) }
    array lines(self) { return __zargv_lines() }
    array args(self) { return __zargv_args() }
    int count(self) { return __zargv_count() }
    string get(self, index, default = "") { return __zargv_get(index, default) }
    bool has(self, flag) { return __zargv_has(flag) }
    string option(self, name, default = "") { return __zargv_option(name, default) }
    string command(self) { return __zargv_command() }
    string program(self) { return __zargv_program() }
    string env(self, name, default = "") { return __zargv_env(name, default) }
    bool piped(self) { return __zargv_piped() }
    void error(self, message) { __zargv_error(message) }
    void exit(self, code = 0) { __zargv_exit(code) }
}
)ZLZARGV"},
  {"f","// f is built into ZL now; this import is kept so old programs still compile\n"},
  {"media",R"ZLMEDIA(
// =====================================================================
//  media codecs — zp3 (audio) and zp4 (video), lossless, written in ZL
//
//  Every value is first PREDICTED from earlier values; only the small
//  difference ("residual") is stored. Runs of zeros (silence, still
//  pixels) become one short token. Everything else is Rice-coded:
//  small numbers take few bits. Decoding gives back the exact input.
// =====================================================================

// powers of two, used instead of bit shifts
ints mc_pow2() {
    p = ints(63)
    v = 1
    for (i = 0; i < 63; i++) {
        p[i] = v
        if (i < 62) { v = v * 2 }
    }
    return p
}

// residual -> unsigned code (1, 2, 3 ... ; 0 is kept for "run of zeros")
int mc_zig(int r) {
    if (r > 0) { return 2 * r - 1 }
    return -2 * r
}

int mc_unzig(int u) {
    if (u % 2 == 1) { return (u + 1) / 2 }
    return -(u / 2)
}

// ---- bit writer: state w = [byte position, bit buffer, bits in buffer] ----
void mc_put(ints out, ints w, ints p2, int value, int nbits) {
    w[1] = w[1] * p2[nbits] + value
    w[2] = w[2] + nbits
    while (w[2] >= 8) {
        d = p2[w[2] - 8]
        out[w[0]] = w[1] / d
        w[1] = w[1] % d
        w[0] += 1
        w[2] -= 8
    }
}

void mc_flush(ints out, ints w, ints p2) {
    if (w[2] > 0) { mc_put(out, w, p2, 0, 8 - w[2]) }
}

// Rice code: q ones, a zero, then k bits; very large values are escaped
void mc_rice(ints out, ints w, ints p2, int u, int k) {
    q = u / p2[k]
    if (q < 24) {
        mc_put(out, w, p2, (p2[q] - 1) * 2, q + 1)
        if (k > 0) { mc_put(out, w, p2, u % p2[k], k) }
    } else {
        mc_put(out, w, p2, p2[24] - 1, 24)
        mc_put(out, w, p2, u / p2[16], 24)
        mc_put(out, w, p2, u % p2[16], 16)
    }
}

// Elias gamma code for run lengths (n >= 1)
void mc_gamma(ints out, ints w, ints p2, int n) {
    L = 0
    while (L < 40 && p2[L + 1] <= n) { L += 1 }
    if (L > 0) { mc_put(out, w, p2, 0, L) }
    mc_put(out, w, p2, n, L + 1)
}

// code n residuals into out starting at byte `at`; returns the end byte, or -1 if out is too small
int mc_encode(ints res, int n, ints out, int at, ints p2) {
    w = ints(3)
    w[0] = at
    for (b = 0; b < n; b += 4096) {
        e = b + 4096
        if (e > n) { e = n }
        if (w[0] + (e - b) * 8 + 64 > len(out)) { return -1 }
        // pick k from the average size of the codes in this block
        total = 0
        for (i = b; i < e; i++) { total = total + mc_zig(res[i]) }
        mean = total / (e - b)
        k = 0
        while (k < 24 && p2[k + 1] <= mean) { k += 1 }
        mc_put(out, w, p2, k, 5)
        i = b
        while (i < e) {
            if (res[i] == 0) {
                run = 0
                while (i < e && res[i] == 0) {
                    run += 1
                    i += 1
                }
                mc_rice(out, w, p2, 0, k)
                mc_gamma(out, w, p2, run)
            } else {
                mc_rice(out, w, p2, mc_zig(res[i]), k)
                i += 1
            }
        }
    }
    mc_flush(out, w, p2)
    return w[0]
}

// ---- bit reader: state r = [byte position, bit buffer, bits in buffer] ----
void mc_fill(ints data, ints r) {
    while (r[2] <= 48 && r[0] < len(data)) {
        r[1] = r[1] * 256 + data[r[0]]
        r[0] += 1
        r[2] += 8
    }
}

int mc_get(ints data, ints r, ints p2, int nbits) {
    if (nbits == 0) { return 0 }
    if (r[2] < nbits) { mc_fill(data, r) }
    if (r[2] < nbits) { return 0 }
    d = p2[r[2] - nbits]
    v = r[1] / d
    r[1] = r[1] % d
    r[2] = r[2] - nbits
    return v
}

int mc_unrice(ints data, ints r, ints p2, int k) {
    q = 0
    while (q < 24 && mc_get(data, r, p2, 1) == 1) { q += 1 }
    if (q == 24) {
        hi = mc_get(data, r, p2, 24)
        return hi * p2[16] + mc_get(data, r, p2, 16)
    }
    return q * p2[k] + mc_get(data, r, p2, k)
}

int mc_ungamma(ints data, ints r, ints p2) {
    L = 0
    while (L < 40 && mc_get(data, r, p2, 1) == 0) { L += 1 }
    return p2[L] + mc_get(data, r, p2, L)
}

// decode n residuals starting at byte `at`; returns the end byte
int mc_decode(ints data, int at, ints res, int n, ints p2) {
    r = ints(3)
    r[0] = at
    for (b = 0; b < n; b += 4096) {
        e = b + 4096
        if (e > n) { e = n }
        k = mc_get(data, r, p2, 5)
        i = b
        while (i < e) {
            u = mc_unrice(data, r, p2, k)
            if (u == 0) {
                run = mc_ungamma(data, r, p2)
                for (j = 0; j < run; j++) {
                    if (i < e) {
                        res[i] = 0
                        i += 1
                    }
                }
            } else {
                res[i] = mc_unzig(u)
                i += 1
            }
        }
    }
    // the reader may have read ahead: give back whole unused bytes
    return r[0] - r[2] / 8
}

// ---- audio prediction (fixed predictors like FLAC) ----
int mc_predict(ints x, int i, int order) {
    if (order == 0 || i < 1) { return 0 }
    if (order == 1 || i < 2) { return x[i - 1] }
    if (order == 2 || i < 3) { return 2 * x[i - 1] - x[i - 2] }
    return 3 * x[i - 1] - 3 * x[i - 2] + x[i - 3]
}

int mc_best_order(ints x, int start, int n) {
    best = 0
    bestsum = -1
    for (order = 0; order <= 3; order++) {
        sum = 0
        for (i = start; i < start + n; i++) { sum = sum + abs(x[i] - mc_predict(x, i, order)) }
        if (bestsum < 0 || sum < bestsum) {
            bestsum = sum
            best = order
        }
    }
    return best
}

void mc_residuals(ints x, int start, int n, int order, ints res) {
    for (i = 0; i < n; i++) { res[i] = x[start + i] - mc_predict(x, start + i, order) }
}

void mc_unresiduals(ints x, int start, int n, int order, ints res) {
    for (i = 0; i < n; i++) { x[start + i] = res[i] + mc_predict(x, start + i, order) }
}

// floor division by 2 (also right for negative numbers)
int mc_half(int v) {
    m = v % 2
    if (m < 0) { m = m + 2 }
    return (v - m) / 2
}

// ---- 16-bit little endian samples <-> numbers ----
void mc_bytes_to_pcm(ints raw, int nbytes, ints pcm) {
    for (i = 0; i + 1 < nbytes; i += 2) {
        v = raw[i] + 256 * raw[i + 1]
        if (v >= 32768) { v = v - 65536 }
        pcm[i / 2] = v
    }
}

void mc_pcm_to_bytes(ints pcm, int n, ints raw) {
    for (i = 0; i < n; i++) {
        v = pcm[i]
        if (v < 0) { v = v + 65536 }
        raw[2 * i] = v % 256
        raw[2 * i + 1] = v / 256
    }
}

void mc_put32(ints out, int at, int v) {
    out[at] = v % 256
    out[at + 1] = (v / 256) % 256
    out[at + 2] = (v / 65536) % 256
    out[at + 3] = (v / 16777216) % 256
}

int mc_get32(ints d, int at) {
    return d[at] + d[at + 1] * 256 + d[at + 2] * 65536 + d[at + 3] * 16777216
}

// ---- zp3: whole sound -> bytes ----
//  header: Z P 3 0 | version | channels | rate (4) | frames (4)
ints zp3_encode(ints pcm, int frames, int channels, int rate) {
    p2 = mc_pow2()
    total = frames * channels
    cap = total * 3 + 1024
    out = ints(cap)
    out[0] = 90
    out[1] = 80
    out[2] = 51
    out[3] = 48
    out[4] = 1
    out[5] = channels
    mc_put32(out, 6, rate)
    mc_put32(out, 10, frames)
    at = 14
    // split channels; stereo becomes mid / side (they are much smaller)
    chans = ints(total)
    for (f = 0; f < frames; f++) {
        if (channels == 2) {
            l = pcm[2 * f]
            r = pcm[2 * f + 1]
            chans[f] = mc_half(l + r)
            chans[frames + f] = l - r
        } else {
            for (c = 0; c < channels; c++) { chans[c * frames + f] = pcm[f * channels + c] }
        }
    }
    res = ints(4096)
    for (b = 0; b < frames; b += 4096) {
        n = frames - b
        if (n > 4096) { n = 4096 }
        for (c = 0; c < channels; c++) {
            order = mc_best_order(chans, c * frames + b, n)
            mc_residuals(chans, c * frames + b, n, order, res)
            if (at + n * 8 + 64 > cap) {
                // grow the output
                bigger = ints(cap * 2)
                for (i = 0; i < at; i++) { bigger[i] = out[i] }
                out = bigger
                cap = cap * 2
            }
            out[at] = order
            at = mc_encode(res, n, out, at + 1, p2)
        }
    }
    final = ints(at)
    for (i = 0; i < at; i++) { final[i] = out[i] }
    return final
}

// header fields of a zp3 / zp4 byte array
int zp3_channels(ints d) { return d[5] }
int zp3_rate(ints d) { return mc_get32(d, 6) }
int zp3_frames(ints d) { return mc_get32(d, 10) }

bool zp_is(ints d, int kind) {
    return len(d) >= 14 && d[0] == 90 && d[1] == 80 && d[2] == 48 + kind && d[3] == 48
}

// zp3 bytes -> interleaved samples (starting at byte `start` of d)
ints zp3_decode_at(ints d, int start) {
    p2 = mc_pow2()
    channels = d[start + 5]
    frames = mc_get32(d, start + 10)
    chans = ints(frames * channels)
    res = ints(4096)
    at = start + 14
    for (b = 0; b < frames; b += 4096) {
        n = frames - b
        if (n > 4096) { n = 4096 }
        for (c = 0; c < channels; c++) {
            order = d[at]
            at = mc_decode(d, at + 1, res, n, p2)
            mc_unresiduals(chans, c * frames + b, n, order, res)
        }
    }
    pcm = ints(frames * channels)
    for (f = 0; f < frames; f++) {
        if (channels == 2) {
            side = chans[frames + f]
            mid = chans[f] * 2 + abs(side % 2)
            l = mc_half(mid + side)
            pcm[2 * f] = l
            pcm[2 * f + 1] = l - side
        } else {
            for (c = 0; c < channels; c++) { pcm[f * channels + c] = chans[c * frames + f] }
        }
    }
    return pcm
}

ints zp3_decode(ints d) {
    return zp3_decode_at(d, 0)
}

// ---- zp4 video frames ----
// key frame: each value predicted from the same colour of the pixel on the left
// other frames: each value predicted from the same place in the previous frame
void zp4_residuals(ints frame, ints prev, int n, bool key, ints res) {
    for (i = 0; i < n; i++) {
        p = 0
        if (key) {
            if (i >= 3) { p = frame[i - 3] }
        } else {
            p = prev[i]
        }
        res[i] = frame[i] - p
    }
}

void zp4_unresiduals(ints frame, ints prev, int n, bool key, ints res) {
    for (i = 0; i < n; i++) {
        p = 0
        if (key) {
            if (i >= 3) { p = frame[i - 3] }
        } else {
            p = prev[i]
        }
        frame[i] = res[i] + p
    }
}

void mc_copy(ints dst, ints src, int n) {
    for (i = 0; i < n; i++) { dst[i] = src[i] }
}
#import { platform }
// =====================================================================
//  media — play, convert, create and record audio / video
//
//    m = media.open("film.mp4")             // finds the file, reads its info
//    media.play("film.mp4")                 // decode is found automatically
//    media.play("ses.dat", "mp3")           // or say how to decode it
//    media.convert("film.mp4", "zp4")       // our own lossless formats: zp3, zp4
//    media.create("kayit.mp4", "mp4", "screen", 10)   // record 10 s of the screen
//    media.graphics("4k")                   // 4k / 8k / 1080p / width, height
//    media.component("metal")               // metal (Mac) / cuda (NVIDIA) / cpu
//    media.ai(true)                         // needs: api = "https://..."
//
//  ffmpeg does mp3 / mp4 / wav / mkv ...; zp3 and zp4 are coded by ZL code.
// =====================================================================

module MediaFile {
    __construct__(self, path, kind) {
        self.path = path
        self.type = kind
        self.duration = 0.0
        self.width = 0
        self.height = 0
        self.fps = 0.0
        self.has_video = false
        self.has_audio = false
    }
    void play(self, decode = "") { media.play(self.path, decode) }
    string convert(self, to) { return media.convert(self.path, to) }
    void info(self) {
        log("--- media: ", self.path, " ---")
        log(" type: ", self.type, ", length: ", self.duration, " s")
        if (self.has_video) { log(" video: ", self.width, " x ", self.height, " @ ", self.fps, " fps") }
        if (self.has_audio) { log(" audio: yes") }
    }
}

module media {
    __construct__(self) {
        self.width = 0
        self.height = 0
        self.fullscreen = false
        self.fps = 0
        self.scaler = "lanczos"
        self.device = "auto"
        self.use_ai = false
        self.api = ""
        self.api_key = ""
        self.ai_model = "realesr-animevideov3"
        self.play_fps = 0.0
        self.zp4_kind = "small"
        self.ai_models = ""
        self.last_bar = -1.0
        self.temp = __zargv_env("TMPDIR", "/tmp")
        self.mac = __media_capture("uname") == "Darwin\n"
        self.sock = self.temp + "/zl-media-player.sock"
        self.app = "auto"
        self.win_w = 1280
        self.win_h = 720
    }

    // which window plays video: "window" (ZL's own window, like zgraphics) / "mpv" / "ffplay" / "auto"
    void player_app(self, name) { self.app = name }

    // size of ZL's window on the screen (the picture inside can still be 4k / 8k)
    void window(self, width, height) {
        self.win_w = width
        self.win_h = height
    }

    bool window_ok(self) {
        if (self.app == "mpv" || self.app == "ffplay") { return false }
        if (__zargv_env("ZL_GRAPHICS_BRIDGE", "") != "") { return true }
        return self.mac && f.exists(__zargv_env("HOME", "") + "/.zl/graphics/bridge.so")
    }

    string start_audio(self, wav) {
        player = "ffplay -nodisp -autoexit -v quiet "
        if (self.mac) { player = "afplay " }
        return __re_replace(__media_capture(player + self.q(wav) + " >/dev/null 2>&1 & echo $!"), "\\s+", "")
    }

    void stop_audio(self, pid) {
        if (pid != "") { __media_run("kill " + pid + " 2>/dev/null") }
    }

    // any sound file -> a temporary wav (what afplay always understands)
    string to_wav(self, path) {
        k = self.kind_of(path)
        if (k == "zp3" || k == "zp4") { return self.zp_wav(path) }
        wav = self.temp_file(".wav")
        __media_run("ffmpeg -v quiet -y -i " + self.q(path) + " -vn -ac 2 -ar 44100 " + self.q(wav))
        return wav
    }

    // sound of a zp3 file / inside a zp4 -> temporary raw s16le stereo 44.1 kHz ("" if none).
    // Decoded by the native codec on every core.
    string zp_sound(self, path) {
        raw = self.temp_file(".raw")
        int at = 0
        if (self.kind_of(path) == "zp4") { at = -1 }
        if (__zp3_decode(path, at, raw) <= 0) {
            if (f.exists(raw)) { f.delete(raw) }
            return ""
        }
        return raw
    }

    string zp_wav(self, path) {
        raw = self.zp_sound(path)
        if (raw == "") { return "" }
        wav = self.temp_file(".wav")
        __media_run("ffmpeg -v quiet -y -f s16le -ar 44100 -ac 2 -i " + self.q(raw) + " " + self.q(wav))
        f.delete(raw)
        return wav
    }

    // any file's sound -> temporary raw s16le stereo 44.1 kHz ("" if none)
    string sound_raw(self, path) {
        k = self.kind_of(path)
        if (k == "zp3" || k == "zp4") { return self.zp_sound(path) }
        raw = self.temp_file(".raw")
        __media_run("ffmpeg -v quiet -y -i " + self.q(path) + " -vn -f s16le -ac 2 -ar 44100 " + self.q(raw))
        if (!f.exists(raw)) { return "" }
        if (f.size(raw) == 0) {
            f.delete(raw)
            return ""
        }
        return raw
    }

    void play_audio(self, path) {
        wav = self.to_wav(path)
        if (!f.exists(wav)) {
            log("[media] no sound in ", path)
            return
        }
        log("[media] playing ", path)
        if (self.mac) { __media_run("afplay " + self.q(wav)) }
        else { __media_run("ffplay -nodisp -autoexit -v quiet " + self.q(wav)) }
        f.delete(wav)
    }

    // open ZL's window that fits the screen, for a picture of pw x ph
    void open_window(self, pw, ph, title) {
        float k = 1.0
        if (pw > self.win_w) { k = float(self.win_w) / pw }
        if (ph * k > self.win_h) { k = float(self.win_h) / ph }
        window_open(int(pw * k), int(ph * k), title)
    }

    // show frames in time; late frames are skipped so the picture keeps up with the sound
    bool show_frame(self, buf, pw, ph, fps, start, i) {
        float target = start + i / fps
        float now = __media_now()
        if (now > target + 1.0 / fps) { return window_running() }
        if (target > now) { __media_sleep(target - now) }
        window_present(buf, pw, ph)
        return window_running()
    }

    void play_window(self, path) {
        m = self.open(path)
        if (m == None) { return }
        if (!m.has_video) {
            self.play_audio(path)
            return
        }
        int W = m.width
        int H = m.height
        float fps = m.fps
        if (fps <= 0.0) { fps = 30.0 }
        rate = " -fps_mode passthrough"
        if (self.fps > 0 && float(self.fps) < fps) {
            fps = float(self.fps)
            rate = " -vf fps=" + string(self.fps)
        }
        if (self.fps > 0) { fps = float(self.fps) }
        // picture size: the video size, or the media.graphics() size (same shape)
        int pw = W
        int ph = H
        if (self.width > 0) {
            float s = float(self.width) / W
            float s2 = float(self.height) / H
            if (s2 < s) { s = s2 }
            pw = int(W * s / 2) * 2
            ph = int(H * s / 2) * 2
        }
        self.open_window(pw, ph, "ZL Media - " + __re_replace(path, "^.*/", ""))
        buf = buffer_alloc(pw * ph * 4)
        vf = "scale=" + string(pw) + ":" + string(ph) + ":flags=" + self.scaler
        if (self.fps > 0) { vf = vf + ",fps=" + string(self.fps) }
        pipe = __media_popen("ffmpeg -v quiet" + self.hw_in() + " -i " + self.q(path) + " -vf " + self.q(vf) + " -f rawvideo -pix_fmt rgba -", "r")
        pid = ""
        wav = ""
        if (m.has_audio) {
            wav = self.to_wav(path)
            pid = self.start_audio(wav)
        }
        log("[media] playing ", path, " (", pw, " x ", ph, " @ ", fps, " fps) - close the window to stop")
        float start = __media_now()
        int i = 0
        int size = pw * ph * 4
        while (__media_pipe_to_buffer(pipe, buf) == size) {
            if (!self.show_frame(buf, pw, ph, fps, start, i)) { break }
            i += 1
        }
        __media_close(pipe)
        self.stop_audio(pid)
        if (wav != "") { f.delete(wav) }
        buffer_free(buf)
    }

    // ---------------- the full player (buttons, seek bar, volume, fullscreen) ----------------
    // video is decoded at its own size (or the media.graphics size) with the sharpest scaler,
    // and the window scales it smoothly for the screen (Retina sharp)
    int start_decoder(self, path, at_time, pw, ph) {
        vf = "scale=" + string(pw) + ":" + string(ph) + ":flags=lanczos+accurate_rnd+full_chroma_int+full_chroma_inp"
        if (self.fps > 0) { vf = vf + ",fps=" + string(self.fps) }
        elif (self.play_fps > 0.0) { vf = vf + ",fps=" + string(self.play_fps) }
        ss = ""
        if (at_time > 0.0) { ss = " -ss " + string(at_time) }
        return __media_popen("ffmpeg -v quiet" + self.hw_in() + ss + " -i " + self.q(path) + " -vf " + self.q(vf) + " -f rawvideo -pix_fmt rgba -", "r")
    }

    // where the AI layer / media.graphics wants the picture: [width, height] or [0, 0]
    array target_size(self, W, H) {
        if (self.width > 0) { return [self.width, self.height] }
        if (self.use_ai) {
            float s = 3840.0 / W
            float s2 = 2160.0 / H
            if (s2 < s) { s = s2 }
            if (s > 1.0) { return [int(W * s / 2) * 2, int(H * s / 2) * 2] }
            return [W, H]
        }
        return [0, 0]
    }

    // the hardware player (macOS AVFoundation): h264 / hevc / prores up to 4k and 8k, smooth, low CPU
    bool play_native(self, path) {
        m = self.open(path)
        if (m == None || !m.has_video) { return false }
        size = self.target_size(m.width, m.height)
        if (__mp_open_av(path, "ZL Media - " + __re_replace(path, "^.*/", ""), self.use_ai, size[0], size[1]) != 0) { return false }
        float dur = m.duration
        log("[media] playing ", path, " (", m.width, " x ", m.height, ", hardware decoding)  space: pause, arrows: seek / volume, f: fullscreen")
        if (self.use_ai) { log("[media] AI layer on: picture ", size[0], " x ", size[1]) }
        bool playing = true
        bool ended = false
        __mp_play(true)
        float last = -1.0
        while (true) {
            int ev = __mp_poll()
            if (ev == 3) { break }
            if (ev == 1) {
                if (ended) {
                    __mp_seek(0.0)
                    ended = false
                    playing = true
                } else { playing = !playing }
                __mp_play(playing)
            }
            if (ev == 2) {
                __mp_seek(__mp_seek_target())
                ended = false
                if (!playing) {
                    playing = true
                    __mp_play(true)
                }
            }
            float now = __mp_time()
            if (playing && dur > 0.0 && now >= dur - 0.05 && __mp_audio_playing() == 0) {
                ended = true
                playing = false
                __mp_play(false)
            }
            if (now - last > 0.2 || now < last) {
                __mp_set_time(now)
                last = now
            }
            __media_sleep(0.03)
        }
        __mp_close()
        return true
    }

    void play_ui(self, path) {
        if (self.mac && self.kind_of(path) != "zp4" && self.play_native(path)) { return }
        kind = self.kind_of(path)
        bool zp4 = kind == "zp4"
        int W = 0
        int H = 0
        float fps = 30.0
        float dur = 0.0
        wav = ""
        int zh = -1
        if (zp4) {
            zh = __zp4_open(path)
            if (zh < 0) {
                log("[media] not a zp4 file: ", path)
                return
            }
            zinfo = __zp4_info(zh)
            W = int(zinfo[0])
            H = int(zinfo[1])
            fps = float(zinfo[2])
            if (fps <= 0.0) { fps = 30.0 }
            dur = float(zinfo[3]) / fps
            wav = self.zp_wav(path)
        } else {
            m = self.open(path)
            if (m == None) { return }
            if (!m.has_video) {
                self.play_audio(path)
                return
            }
            W = m.width
            H = m.height
            if (m.fps > 0.0) { fps = m.fps }
            dur = m.duration
            if (m.has_audio) { wav = self.to_wav(path) }
        }
        if (self.fps > 0) { fps = float(self.fps) }
        self.play_fps = fps
        int pw = W
        int ph = H
        if (self.width > 0 && !zp4) {
            float s = float(self.width) / W
            float s2 = float(self.height) / H
            if (s2 < s) { s = s2 }
            pw = int(W * s / 2) * 2
            ph = int(H * s / 2) * 2
        }
        __mp_open(pw, ph, "ZL Media - " + __re_replace(path, "^.*/", ""))
        __mp_duration(dur)
        if (self.use_ai) {
            ai_size = self.target_size(pw, ph)
            __mp_set_ai(true, ai_size[0], ai_size[1])
            log("[media] AI layer on: picture ", ai_size[0], " x ", ai_size[1])
        }
        bool has_audio = false
        if (wav != "") { has_audio = __mp_audio(wav) == 0 }
        buf = buffer_alloc(pw * ph * 4)
        int size = pw * ph * 4
        int n = W * H * 3
        // decoder state
        int pipe = -1
        if (!zp4) { pipe = self.start_decoder(path, 0.0, pw, ph) }
        bool playing = true
        bool ended = false
        __mp_play(true)
        float offset = 0.0
        int i = 0
        float base = 0.0
        float started = __media_now()
        float now = 0.0
        float last_ui = -1.0
        log("[media] playing ", path, " (", pw, " x ", ph, " @ ", fps, " fps)  space: pause, arrows: seek / volume, f: fullscreen")
        while (true) {
            int ev = __mp_poll()
            if (ev == 3) { break }
            float seek_to = -1.0
            if (ev == 1) {
                if (ended) {
                    seek_to = 0.0
                    ended = false
                } else {
                    playing = !playing
                    if (playing) { started = __media_now() } else { base = now }
                    __mp_play(playing)
                }
            }
            if (ev == 2) { seek_to = __mp_seek_target() }
            if (seek_to >= 0.0) {
                // jump: restart the decoder at the new time
                if (zp4) {
                    i = int(seek_to * fps)
                    __zp4_seek(zh, i)
                    offset = 0.0
                } else {
                    __media_close(pipe)
                    pipe = self.start_decoder(path, seek_to, pw, ph)
                    offset = seek_to
                    i = 0
                }
                base = seek_to
                started = __media_now()
                now = seek_to
                __mp_seek(seek_to)
                if (!playing) {
                    playing = true
                    __mp_play(true)
                }
            }
            if (!playing) {
                __media_sleep(0.02)
                continue
            }
            // clock: the sound's own time when it plays, otherwise a timer
            now = base + (__media_now() - started)
            if (has_audio && __mp_audio_playing() == 1) {
                now = __mp_time()
                base = now
                started = __media_now()
            }
            float ft = offset + i / fps
            if (ft <= now) {
                bool got = false
                if (zp4) {
                    got = __zp4_read(zh, buf) == size
                } else {
                    got = __media_pipe_to_buffer(pipe, buf) == size
                }
                if (!got) {
                    ended = true
                    playing = false
                    base = dur
                    __mp_play(false)
                    __mp_set_time(dur)
                    continue
                }
                // a frame that is already too late is skipped so the picture keeps up
                if (ft >= now - 1.5 / fps) { __mp_frame(buf, pw, ph) }
                i += 1
            } else {
                wait = ft - now
                if (wait > 0.004) { wait = 0.004 }
                __media_sleep(wait)
            }
            if (now - last_ui > 0.2 || now < last_ui) {
                __mp_set_time(now)
                last_ui = now
            }
        }
        if (pipe >= 0) { __media_close(pipe) }
        if (zh >= 0) { __zp4_close(zh) }
        __mp_close()
        if (wav != "") { f.delete(wav) }
        buffer_free(buf)
    }

    void play_zp4_window(self, path) {
        int h = __zp4_open(path)
        if (h < 0) {
            log("[media] not a zp4 file: ", path)
            return
        }
        info = __zp4_info(h)
        int W = int(info[0])
        int H = int(info[1])
        float fps = float(info[2])
        if (fps <= 0.0) { fps = 30.0 }
        wav = self.zp_wav(path)
        self.open_window(W, H, "ZL Media - " + __re_replace(path, "^.*/", ""))
        buf = buffer_alloc(W * H * 4)
        pid = ""
        if (wav != "") { pid = self.start_audio(wav) }
        log("[media] playing ", path, " (", W, " x ", H, " @ ", fps, " fps, native decoder) - close the window to stop")
        float start = __media_now()
        int i = 0
        while (__zp4_read(h, buf) > 0) {
            if (!self.show_frame(buf, W, H, fps, start, i)) { break }
            i += 1
        }
        self.stop_audio(pid)
        if (wav != "") { f.delete(wav) }
        buffer_free(buf)
        __zp4_close(h)
    }

    bool has(self, program) { return __media_capture("command -v " + program) != "" }

    bool use_mpv(self) {
        if (self.app == "ffplay") { return false }
        if (self.has("mpv")) { return true }
        if (self.app == "mpv") { log("[media] mpv is not installed:  ", platform.hint("mpv")) }
        return false
    }

    // which codec / size a video has: [codec, width, height]
    any probe(self, path) {
        out = __re_replace(__media_capture("ffprobe -v error -select_streams v:0 -show_entries stream=codec_name,width,height -of csv=p=0 " + self.q(path) + " 2>/dev/null"), "\\s+$", "")
        parts = __re_split(out, ",")
        if (len(parts) < 3) { return ["", 0, 0] }
        return [parts[0], int(parts[1]), int(parts[2])]
    }

    // can this computer decode the codec in hardware?
    bool hw_codec(self, codec) {
        if (self.device == "cpu") { return false }
        if (codec == "h264" || codec == "hevc" || codec == "prores" || codec == "mpeg2video" || codec == "mjpeg") { return true }
        if (codec == "vp9") { return self.mac && __re_find(__media_capture("uname -m"), "arm64") != "" }
        if (codec == "av1") {
            if (!self.mac) { return self.device == "cuda" }
            // Apple chips decode AV1 from M3 on
            return __re_find(__media_capture("sysctl -n machdep.cpu.brand_string 2>/dev/null"), "M[3-9]") != ""
        }
        return false
    }

    // mpv: a real player window with buttons, seek bar, volume, playlist (on-screen controller).
    // Settings follow the video: small videos get GPU upscaling + smooth interpolation,
    // big (1440p+) or software-decoded videos get the lightest, fastest path.
    string mpv(self, path = "") {
        cmd = "mpv --force-window=yes --osc=yes --title=ZL-Player --input-ipc-server=" + self.q(self.sock)
        cmd = cmd + " --profile=fast --vo=gpu-next --hwdec=auto"
        if (self.device == "cpu") { cmd = cmd + " --hwdec=no" }
        cmd = cmd + " --cache=yes --demuxer-max-bytes=512MiB --demuxer-readahead-secs=20 --vd-lavc-threads=0 --vd-lavc-dr=yes --framedrop=vo"
        bool light = false
        if (path != "" && f.exists(path)) {
            info = self.probe(path)
            bool hw = self.hw_codec(info[0])
            bool big = info[1] * info[2] >= 2560 * 1440
            if (!hw) {
                light = true
                cmd = cmd + " --vd-lavc-fast --vd-lavc-skiploopfilter=all"
                if (big) {
                    log("[media] ", info[0], " ", info[1], "x", info[2], ": this computer decodes it in software, so it can stutter.")
                    log("[media]   for smooth playback convert it once:  media.convert(video, \"mp4\")  (hardware h264/hevc)")
                }
            }
            if (big) { light = true }
        }
        if (light) {
            cmd = cmd + " --scale=bilinear --cscale=bilinear --dscale=bilinear --interpolation=no --video-sync=audio"
        } else {
            cmd = cmd + " --video-sync=display-resample --interpolation=yes --tscale=oversample"
            if (self.use_ai) { cmd = cmd + " --scale=ewa_lanczossharp --cscale=spline36 --dscale=mitchell --sigmoid-upscaling=yes --deband=yes" }
            elif (self.scaler == "lanczos") { cmd = cmd + " --scale=spline36 --cscale=bilinear" }
            else { cmd = cmd + " --scale=bilinear --cscale=bilinear" }
        }
        if (self.fullscreen) { cmd = cmd + " --fs" }
        cmd = cmd + " --autofit-larger=90%x90%"
        return cmd
    }

    // ---------------- controls (while a player runs in the background) ----------------
    string send(self, json) {
        return __media_capture("printf '%s\\n' " + self.q(json) + " | nc -U -w 1 " + self.q(self.sock) + " 2>/dev/null")
    }
    void pause(self) { self.send("{\"command\":[\"set_property\",\"pause\",true]}") }
    void resume(self) { self.send("{\"command\":[\"set_property\",\"pause\",false]}") }
    void toggle(self) { self.send("{\"command\":[\"cycle\",\"pause\"]}") }
    void seek(self, seconds) { self.send("{\"command\":[\"seek\"," + string(seconds) + ",\"absolute\"]}") }
    void skip(self, seconds) { self.send("{\"command\":[\"seek\"," + string(seconds) + ",\"relative\"]}") }
    void volume(self, level) { self.send("{\"command\":[\"set_property\",\"volume\"," + string(level) + "]}") }
    void next(self) { self.send("{\"command\":[\"playlist-next\"]}") }
    void prev(self) { self.send("{\"command\":[\"playlist-prev\"]}") }
    void stop(self) { self.send("{\"command\":[\"quit\"]}") }
    void fullscreen_toggle(self) { self.send("{\"command\":[\"cycle\",\"fullscreen\"]}") }
    float position(self) {
        found = __re_groups(self.send("{\"command\":[\"get_property\",\"time-pos\"]}"), "\"data\":([0-9.eE+-]+)")
        if (len(found) == 0) { return -1.0 }
        return float(found[0])
    }
    bool playing(self) { return self.send("{\"command\":[\"get_property\",\"pause\"]}") != "" }

    // play many files with next / previous buttons
    void playlist(self, paths, wait = true) {
        if (!self.use_mpv()) {
            for (p in paths) { self.play(p) }
            return
        }
        files = ""
        for (p in paths) { files = files + " " + self.q(p) }
        bg = ""
        if (!wait) { bg = " >/dev/null 2>&1 &" }
        __media_run(self.mpv() + files + bg)
    }

    // formats the player understands (everything ffmpeg / VLC can open)
    void formats(self) {
        log("video: mp4 m4v mov mkv webm avi wmv asf flv f4v 3gp 3g2 ts m2ts mts vob mpg mpeg ogv rm rmvb mxf dv nut y4m gif hevc h264")
        log("audio: mp3 aac m4a wav flac alac ogg oga opus wma ape wv mka ac3 eac3 dts amr aiff au mpc tta spx caf")
        log("zl:    zp3 zp4")
        log("also: DVD / Blu-ray folders, http / rtsp / hls streams (mpv), subtitles srt ass ssa vtt")
    }

    // ---------------- settings ----------------

    // media.graphics("4k") / ("8k") / ("1080p") / ("auto")  or  media.graphics(3840, 2160, true, 60)
    void graphics(self, size = "auto", height = 0, fullscreen = false, fps = 0) {
        if (typeof(size) == "string") {
            s = size
            if (s == "8k") {
                self.width = 7680
                self.height = 4320
            } elif (s == "4k") {
                self.width = 3840
                self.height = 2160
            } elif (s == "1440p" || s == "2k") {
                self.width = 2560
                self.height = 1440
            } elif (s == "1080p") {
                self.width = 1920
                self.height = 1080
            } elif (s == "720p") {
                self.width = 1280
                self.height = 720
            } else {
                self.width = 0
                self.height = 0
            }
        } else {
            self.width = size
            self.height = height
        }
        self.fullscreen = fullscreen
        self.fps = fps
        if (self.width > 0) { log("[media] picture: ", self.width, " x ", self.height, " (", self.scaler, " scaling)") }
    }

    // smoothness of up / down scaling: "lanczos" (sharpest), "bicubic", "bilinear" (fastest)
    void scaling(self, kind) { self.scaler = kind }

    // which hardware decodes / encodes: "metal" (Apple), "cuda" (NVIDIA), "cpu", "auto"
    void component(self, name) {
        if (name == "metal" && !self.mac) {
            log("[media] metal is only on Mac, using cpu")
            self.device = "cpu"
            return
        }
        if (name == "cuda" && self.mac) {
            log("[media] cuda needs an NVIDIA card (not on Mac), using metal")
            self.device = "metal"
            return
        }
        self.device = name
    }

    // AI layer: makes the picture sharper and cleaner while it plays (noise cleanup, high quality
    // upscale to 4k, detail sharpening, automatic tone / colour from Apple's image analysis).
    // If your program also has a variable `api` (and optionally `api_key`), convert / create send
    // files to that API as well.
    // AI layer.
    //   media.ai(true)                    on: sharper picture while playing; convert / create make the
    //                                     video bigger and sharper with a local AI model (no API, no internet
    //                                     after the first download)
    //   media.ai("realesrgan-x4plus")     the same, with another model:
    //       "realesr-animevideov3"    (default) fast, made for video, 2x / 3x / 4x
    //       "realesrgan-x4plus"       best for real photos / films, slow, 4x
    //       "realesrgan-x4plus-anime" drawings / anime, 4x
    //   media.ai(false)                   off
    // If the program has  api = "https://..."  convert / create send the file there instead.
    void ai(self, on = true) {
        bool want = true
        if (typeof(on) == "string") { self.ai_model = on }
        else { want = on }
        self.use_ai = want
        if (!want) {
            log("[media] AI layer: off")
            return
        }
        a = __main_var("api")
        if (a != None && a != "") {
            self.api = a
            k = __main_var("api_key")
            if (k != None) { self.api_key = k }
            log("[media] AI layer: on (player) + API: ", self.api, " (convert / create)")
        } else {
            self.api = ""
            log("[media] AI layer: on (player) + local model ", self.ai_model, " (convert / create)")
        }
    }

    // ---------------- helpers ----------------

    // make the folder of a file if it does not exist yet
    void ensure_dir(self, path) {
        parent = __re_replace(path, "/[^/]*$", "")
        if (parent != path && parent != "" && !f.exists(parent)) { f.mkdir(parent) }
    }

    string q(self, s) { return "'" + replace(s, "'", "'\\''") + "'" }

    string kind_of(self, path) {
        ints head = __media_readfile_head(path)
        if (zp_is(head, 3)) { return "zp3" }
        if (zp_is(head, 4)) { return "zp4" }
        e = __re_replace(path, "^.*\\.", "")
        if (e == path) { return "" }
        // a small zp4 is a Matroska file inside (marked ZL=zp4): every player can read it
        if (__lower(e) == "zp4" && len(head) >= 4 && head[0] == 26 && head[1] == 69) { return "mkv" }
        return e
    }

    // zp4 kind: "small" (default) keeps the video's own compressed picture (no quality loss
    // against the file you give it, about the same size); "lossless" stores every pixel (huge)
    void zp4_mode(self, mode) {
        self.zp4_kind = mode
        log("[media] zp4: ", mode)
    }

    void zp4_small(self, path, out) {
        m = self.open(path)
        if (m == None || !m.has_video) {
            log("[media] no video in ", path)
            return
        }
        vf = self.scale_filter()
        bool fits = vf == "" || ((m.width == self.width || m.height == self.height) && (self.fps <= 0 || int(m.fps + 0.5) == self.fps))
        if (fits) {
            log("[media] ", path, " -> zp4 (small: the picture is kept as it is, nothing is re-encoded)")
            self.ffmpeg_bar("-y -i " + self.q(path) + " -map 0:v:0 -map 0:a? -c copy -metadata ZL=zp4 -f matroska " + self.q(out), "zp4", m.duration)
            if (f.exists(out) && f.size(out) > 0) { return }
        }
        enc = " -c:v libx265 -crf 16 -preset medium -x265-params log-level=error -c:a copy"
        if (self.mac && self.device != "cpu") { enc = " -c:v hevc_videotoolbox -q:v 75 -tag:v hvc1 -c:a copy" }
        opt = ""
        if (vf != "") { opt = " -vf " + self.q(vf) }
        log("[media] ", path, " -> zp4 (small, new size: HEVC on the hardware)")
        self.ffmpeg_bar("-y" + self.hw_in() + " -i " + self.q(path) + " -map 0:v:0 -map 0:a?" + opt + enc + " -metadata ZL=zp4 -f matroska " + self.q(out), "zp4", m.duration)
    }

    string hw_in(self) {
        if (self.device == "metal" || (self.device == "auto" && self.mac)) { return " -hwaccel videotoolbox" }
        if (self.device == "cuda") { return " -hwaccel cuda" }
        return ""
    }

    string video_encoder(self, kind) {
        if (kind == "mp4" || kind == "mov" || kind == "mkv") {
            if (self.device == "metal" || (self.device == "auto" && self.mac)) { return " -c:v hevc_videotoolbox -q:v 65 -tag:v hvc1 -c:a aac -b:a 192k" }
            if (self.device == "cuda") { return " -c:v h264_nvenc -preset p5" }
            return " -c:v libx264 -preset veryfast -crf 18"
        }
        return ""
    }

    string scale_filter(self) {
        if (self.width <= 0) { return "" }
        v = "scale=" + string(self.width) + ":" + string(self.height) + ":flags=" + self.scaler + ":force_original_aspect_ratio=decrease"
        if (self.fps > 0) { v = v + ",fps=" + string(self.fps) }
        return v
    }

    string player(self) {
        cmd = "ffplay -v quiet -autoexit -window_title ZL"
        if (self.device == "metal") { cmd = "SDL_RENDER_DRIVER=metal " + cmd }
        if (self.device == "cuda") { cmd = "SDL_RENDER_DRIVER=opengl " + cmd }
        if (self.fullscreen) { cmd = cmd + " -fs" }
        if (self.width > 0) { cmd = cmd + " -x " + string(self.width) + " -y " + string(self.height) }
        sf = self.scale_filter()
        if (sf != "") { cmd = cmd + " -vf " + self.q(sf) }
        return cmd
    }

    bool need_ffmpeg(self) {
        if (__media_capture("command -v ffmpeg") == "") {
            log("[media] ffmpeg is needed. Install it:  ", platform.hint("ffmpeg"))
            return false
        }
        return true
    }

    string temp_file(self, ending) {
        return self.temp + "/zl-media-" + string(int(rand() * 1000000000)) + ending
    }

    // ---------------- open ----------------

    any open(self, path) {
        if (!f.exists(path)) {
            log("[media] file not found: ", path)
            return None
        }
        m = MediaFile(path, self.kind_of(path))
        if (m.type == "zp3") {
            ints h = __media_readfile_head(path)
            m.has_audio = true
            if (len(h) >= 14 && zp3_rate(h) > 0) { m.duration = float(zp3_frames(h)) / zp3_rate(h) }
            return m
        }
        if (m.type == "zp4") {
            int zh = __zp4_open(path)
            if (zh < 0) { return m }
            info = __zp4_info(zh)
            __zp4_close(zh)
            m.has_video = true
            m.width = int(info[0])
            m.height = int(info[1])
            m.fps = float(info[2])
            m.has_audio = int(info[4]) >= 0
            if (m.fps > 0.0) { m.duration = float(info[3]) / m.fps }
            return m
        }
        info = __media_capture("ffprobe -v error -show_entries format=duration:stream=codec_type,width,height,r_frame_rate,avg_frame_rate -of compact " + self.q(path) + " 2>/dev/null")
        dur = __re_groups(info, "duration=([0-9.]+)")
        if (len(dur) > 0) { m.duration = float(dur[0]) }
        m.has_audio = __re_find(info, "codec_type=audio") != ""
        if (__re_find(info, "codec_type=video") != "") {
            m.has_video = true
            m.width = int(__re_groups(info, "width=([0-9]+)")[0])
            m.height = int(__re_groups(info, "height=([0-9]+)")[0])
            fr = __re_groups(info, "avg_frame_rate=([0-9]+)/([0-9]+)")
            if (len(fr) != 2 || fr[0] == "0" || fr[1] == "0") { fr = __re_groups(info, "r_frame_rate=([0-9]+)/([0-9]+)") }
            if (len(fr) == 2 && fr[1] != "0") { m.fps = float(fr[0]) / float(fr[1]) }
        }
        return m
    }

    // ---------------- play ----------------

    void play(self, path, decode = "", wait = true) {
        stream = __re_find(path, "^[a-z]+://") != ""
        if (!stream && !f.exists(path)) {
            log("[media] file not found: ", path)
            return
        }
        if (!self.need_ffmpeg()) { return }
        kind = decode
        if (kind == "") { kind = self.kind_of(path) }
        source = path
        if (self.use_ai && self.api != "" && !stream && kind != "zp3" && kind != "zp4") { source = self.enhance(path) }
        bg = ""
        if (!wait) { bg = " >/dev/null 2>&1 &" }
        if (self.app != "mpv" && self.app != "ffplay" && !stream && kind != "zp3" && __mp_ok()) {
            self.play_ui(source)
            return
        }
        if (self.window_ok() && !stream) {
            if (kind == "zp4") { self.play_zp4_window(source) }
            elif (kind == "zp3") { self.play_audio(source) }
            else { self.play_window(source) }
            return
        }
        if (self.use_mpv()) {
            if (kind == "zp4" && __mp_ok()) {
                // mpv can only get a zp4 as a stream (no seeking), ZL's own window can seek
                log("[media] zp4 opens in ZL's window (space = pause, arrows = seek)")
                self.play_ui(source)
                return
            }
            if (kind == "zp3") {
                wav = self.zp_wav(path)
                if (wav != "") {
                    __media_run(self.mpv(wav) + " " + self.q(wav))
                    f.delete(wav)
                }
                return
            }
            if (kind == "zp4") {
                self.zp4_or_zp3_to_player(path, kind, self.mpv() + " -" + bg)
                return
            }
            fmt = ""
            if (decode != "") { fmt = " --demuxer-lavf-format=" + self.ff_format(decode) }
            __media_run(self.mpv(source) + fmt + " " + self.q(source) + bg)
            return
        }
        if (kind == "zp3") {
            raw = self.zp_sound(path)
            if (raw != "") {
                __media_run(self.player() + " -f s16le -ar 44100 -ch_layout stereo " + self.q(raw))
                f.delete(raw)
            }
            return
        }
        if (kind == "zp4") {
            self.zp4_to(path, "- | " + self.player() + " -", "nut")
            return
        }
        // everything else: ffplay decodes with the format we were told (or finds it itself)
        fmt = ""
        if (decode != "") { fmt = " -f " + self.ff_format(decode) }
        __media_run(self.player() + fmt + " " + self.q(source) + bg)
    }

    // our formats are decoded by ZL and streamed into the player
    void zp4_or_zp3_to_player(self, path, kind, player) {
        if (kind == "zp4") {
            self.zp4_to(path, "- | " + player, "nut")
            return
        }
        raw = self.zp_sound(path)
        if (raw == "") { return }
        __media_run("ffmpeg -v quiet -f s16le -ar 44100 -ch_layout stereo -i " + self.q(raw) + " -f nut - | " + player)
        f.delete(raw)
    }

    string ff_format(self, kind) {
        if (kind == "mp4" || kind == "m4a" || kind == "mov") { return "mov" }
        if (kind == "mkv" || kind == "webm") { return "matroska" }
        if (kind == "ogg") { return "ogg" }
        return kind
    }

    string layout(self, channels) {
        if (channels == 1) { return "mono" }
        return "stereo"
    }

    void write_pcm(self, path, pcm) {
        ints p = pcm
        raw = ints(len(p) * 2)
        mc_pcm_to_bytes(p, len(p), raw)
        __media_writefile(path, raw)
    }

    // decode any audio file to 16-bit stereo 44.1 kHz samples
    ints read_pcm(self, path) {
        raw = self.sound_raw(path)
        if (raw == "") { return ints(0) }
        ints b = __media_readfile(raw)
        f.delete(raw)
        pcm = ints(len(b) / 2)
        mc_bytes_to_pcm(b, len(b), pcm)
        return pcm
    }

    // ---------------- convert ----------------

    // media.convert("a.mp3", "zp3"), ("a.zp3", "mp3"), ("film.mp4", "zp4"), ("film.zp4", "mp4") ...
    string convert(self, path, to, target = "") {
        if (!f.exists(path)) {
            log("[media] file not found: ", path)
            return ""
        }
        if (!self.need_ffmpeg()) { return "" }
        out = target
        if (out == "") { out = __re_replace(path, "\\.[A-Za-z0-9]+$", "") + "." + to }
        if (out == path) { out = __re_replace(path, "\\.[A-Za-z0-9]+$", "") + "_new." + to }
        self.ensure_dir(out)
        from = self.kind_of(path)
        source = path
        made = ""
        if (self.use_ai && from == "zp4") {
            // zp4 -> a normal video first, so the AI can work on it
            made = self.temp_file(".mp4")
            log("[media] zp4 -> video for the AI ...")
            self.zp4_to(path, self.q(made), "")
            if (f.exists(made)) {
                path = made
                from = "mp4"
            }
        }
        if (self.use_ai && from != "zp3" && from != "zp4") { source = self.enhance(path) }
        if (to == "zp3") {
            log("[media] ", path, " -> zp3 ...")
            raw = self.sound_raw(source)
            if (raw != "") {
                __zp3_encode(raw, out, "file")
                f.delete(raw)
            }
        } elif (to == "zp4") {
            if (self.zp4_kind == "lossless") { self.video_to_zp4(source, out) }
            else { self.zp4_small(source, out) }
        } elif (from == "zp3") {
            raw = self.zp_sound(path)
            if (raw != "") {
                __media_run("ffmpeg -v quiet -y -f s16le -ar 44100 -ac 2 -i " + self.q(raw) + " " + self.q(out))
                f.delete(raw)
            }
        } elif (from == "zp4") {
            self.zp4_to(path, self.q(out), "")
        } else {
            vf = self.scale_filter()
            opt = ""
            if (vf != "") { opt = " -vf " + self.q(vf) }
            self.ffmpeg_bar("-y" + self.hw_in() + " -i " + self.q(source) + opt + self.video_encoder(to) + " " + self.q(out), to, self.seconds_of(source))
            if (!f.exists(out) && self.device != "cpu" && self.device != "auto") {
                log("[media] ", self.device, " did not work here, trying cpu")
                old = self.device
                self.device = "cpu"
                self.ffmpeg_bar("-y -i " + self.q(source) + opt + self.video_encoder(to) + " " + self.q(out), to, self.seconds_of(source))
                self.device = old
            }
        }
        if (made != "" && f.exists(made)) { f.delete(made) }
        if (source != path && __re_find(source, "_ai\\.mp4$") != "" && (to != "mp4" || made != "") && f.exists(source)) { f.delete(source) }
        if (!f.exists(out)) {
            log("[media] could not convert ", path, " to ", to)
            return ""
        }
        log("[media] ", path, " -> ", out, " (", f.size(out), " bytes)")
        return out
    }

    // ---------------- progress bar ----------------
    // [media] zp4  [##########----------]  48%  1320/2750 frames  41.2 fps  left 0:35
    void progress(self, label, done, total, unit, started) {
        float now = __media_now()
        if (done < total && now - self.last_bar < 0.25) { return }
        self.last_bar = now
        float spent = now - started
        if (spent < 0.001) { spent = 0.001 }
        float speed = float(done) / spent
        line = "[media] " + label + " "
        if (total > 0) {
            int pct = done * 100 / total
            if (pct > 100) { pct = 100 }
            bar = ""
            int i = 0
            while (i < 20) {
                if (i < pct / 5) { bar = bar + "#" } else { bar = bar + "-" }
                i += 1
            }
            line = line + "[" + bar + "] " + string(pct) + "% " + string(done) + "/" + string(total)
            if (speed > 0.0 && done < total) { line = line + " EST: " + self.clock(int(float(total - done) / speed)) }
        } else {
            line = line + string(done) + " " + unit
        }
        line = line + " " + string(int(speed)) + " " + unit + "/s"
        __status(line)
    }

    void progress_end(self) { __print("\n") }

    int cols(self) {
        c = __re_replace(__media_capture("tput cols 2>/dev/null"), "[^0-9]", "")
        if (c == "" || int(c) < 20) { return 79 }
        return int(c) - 1
    }

    string clock(self, seconds) {
        int h = seconds / 3600
        int m = seconds / 60 % 60
        int s = seconds % 60
        t = string(m) + ":" + substr(string(100 + s), 1, 3)
        if (h > 0) { t = string(h) + ":" + substr(string(100 + m), 1, 3) + ":" + substr(string(100 + s), 1, 3) }
        return t
    }

    // run ffmpeg (args after "ffmpeg") with a progress bar and the time left (EST)
    void ffmpeg_bar(self, args, label, seconds) {
        script = self.temp + "/zl-media-bar.awk"
        f.write(script, "$1==\"out_time_us\"{t=$2/1000000}\n$1==\"speed\"{v=$2; sub(/x/,\"\",v); v=v+0}\n$1==\"progress\"{\n if($2==\"end\"){t=T}\n p=(T>0)?int(t*100/T):0; if(p>100)p=100\n b=\"\"; for(i=0;i<20;i++){b=b ((i<int(p/5))?\"#\":\"-\")}\n e=(v>0&&T>t)?(T-t)/v:0\n l=sprintf(\"[media] %s [%s] %3d%% %s/%s %.1fx EST: %s\", L, b, p, c(t), c(T), v, c(e)); printf \"\\r%s\\033[K\", substr(l,1,W)\n fflush()\n}\nEND{print \"\"}\nfunction c(x, h,m,s){x=int(x);h=int(x/3600);m=int(x/60)%60;s=x%60;if(h>0)return sprintf(\"%d:%02d:%02d\",h,m,s);return sprintf(\"%d:%02d\",m,s)}\n")
        __media_run("ffmpeg -nostdin -v error -nostats -progress pipe:1 " + args + " | awk -F= -v T=" + string(seconds) + " -v L=" + self.q(label) + " -v W=" + string(self.cols()) + " -f " + self.q(script))
    }

    float seconds_of(self, path) {
        m = self.open(path)
        if (m == None) { return 0.0 }
        return m.duration
    }

    // ---------------- zp4 ----------------
    //  Z P 4 0 | width (2) | height (2) | fps (1) | then chunks:
    //  'F' key(1) length(4) data  ...  'A' length(4) zp3-bytes  'E'

    void video_to_zp4(self, path, out) {
        m = self.open(path)
        if (m == None || !m.has_video) {
            log("[media] no video in ", path)
            return
        }
        vf = self.scale_filter()
        // already the asked size and rate (e.g. made by the AI step)? then no scaling
        bool fits = (m.width == self.width || m.height == self.height) && (self.fps <= 0 || int(m.fps + 0.5) == self.fps)
        scaled = ""
        if (vf != "" && !fits) {
            // scale once, then code the scaled copy
            scaled = self.temp_file(".mkv")
            log("[media] scaling first (", vf, ") ...")
            self.ffmpeg_bar("-y -i " + self.q(path) + " -vf " + self.q(vf) + " -c:v ffv1 -c:a copy " + self.q(scaled), "scaling", m.duration)
            if (!f.exists(scaled)) {
                log("[media] scaling failed")
                return
            }
            path = scaled
            m = self.open(scaled)
        }
        int W = m.width
        int H = m.height
        int fps = int(m.fps + 0.5)
        if (fps < 1) { fps = 30 }
        int total = int(m.duration * float(fps) + 0.5)
        log("[media] ", path, " -> zp4  (", W, " x ", H, ", ", fps, " fps, about ", total, " frames, native codec on every core)   Ctrl+C stops")
        int count = __zp4_encode("ffmpeg -nostdin -v quiet -threads 0" + self.hw_in() + " -i " + self.q(path) + " -vf fps=" + string(fps) + " -f rawvideo -pix_fmt rgb24 -", out, W, H, fps, total, "zp4")
        if (m.has_audio) {
            log("[media] sound -> zp3 ...")
            raw = self.sound_raw(path)
            if (raw != "") {
                __zp3_encode(raw, out, "chunk")
                f.delete(raw)
            }
        }
        endmark = ints(1)
        endmark[0] = 69
        __media_writefile(out, endmark, 1, true)
        log("[media] zp4: ", count, " frames ", W, " x ", H, " @ ", fps, " fps")
        if (scaled != "") { f.delete(scaled) }
    }

    // decode a zp4 and hand raw frames (+ sound) to ffmpeg: into a file or a player
    void zp4_to(self, path, target, container) {
        int h = __zp4_open(path)
        if (h < 0) {
            log("[media] not a zp4 file: ", path)
            return
        }
        info = __zp4_info(h)
        __zp4_close(h)
        int W = int(info[0])
        int H = int(info[1])
        int fps = int(info[2])
        raw = self.zp_sound(path)
        audio = ""
        if (raw != "") { audio = " -f s16le -ar 44100 -ac 2 -i " + self.q(raw) }
        fmt = ""
        if (container == "nut") { fmt = " -c:v rawvideo -c:a pcm_s16le -f nut" }
        elif (container == "raw") { fmt = " -an -f rawvideo" }
        else { fmt = self.video_encoder("mp4") }
        label = ""
        if (container != "nut" && container != "raw") { label = "zp4 -> video" }
        __zp4_pipe(path, "ffmpeg -v quiet -y -f rawvideo -pix_fmt rgb24 -s " + string(W) + "x" + string(H) + " -r " + string(fps) + " -i -" + audio + fmt + " " + target, label)
        if (raw != "") { f.delete(raw) }
    }

    // ---------------- create / record ----------------

    // media.create("yeni.zp3", "zp3")                     -> empty file
    // media.create("ekran.mp4", "mp4", "screen", 10)      -> record the screen for 10 s
    // media.create("bolge.mp4", "mp4", "region", 10, [x, y, w, h])
    // media.create("kamera.mp4", "mp4", "camera", 10)
    // media.create("ses.zp3", "zp3", "mic", 10)
    // seconds = 0 records until you press q in the terminal
    any create(self, target, kind = "", source = "", seconds = 0, region = None) {
        k = kind
        if (k == "") { k = self.kind_of(target) }
        self.ensure_dir(target)
        if (source == "") {
            if (k == "zp3") { __media_writefile(target, zp3_encode(ints(0), 0, 2, 44100)) }
            elif (k == "zp4") {
                h = ints(10)
                h[0] = 90
                h[1] = 80
                h[2] = 52
                h[3] = 48
                h[4] = 128
                h[5] = 7
                h[6] = 56
                h[7] = 4
                h[8] = 30
                h[9] = 69
                __media_writefile(target, h)
            } else {
                if (!self.need_ffmpeg()) { return None }
                __media_run("ffmpeg -v quiet -y -f lavfi -i anullsrc -t 0.1 " + self.q(target))
            }
            log("[media] created ", target)
            return self.open(target)
        }
        if (!self.need_ffmpeg()) { return None }
        recorded = target
        if (k == "zp3") { recorded = self.temp_file(".wav") }
        if (k == "zp4") { recorded = self.temp_file(".mkv") }
        if (platform.wsl) {
            if (platform.has("ffmpeg.exe")) { return self.create_windows(target, k, recorded, source, seconds, region) }
            log("[media] WSL: Linux cannot see the Windows screen / camera; install ffmpeg on Windows (in PowerShell: winget install ffmpeg), then try again")
            log("[media] recording the WSL (Linux) display instead")
        }
        input_part = self.capture_input(source, region)
        if (input_part == "") { return None }
        dur = ""
        if (seconds > 0) {
            dur = " -t " + string(seconds)
            log("[media] recording ", source, " for ", seconds, " s -> ", target)
        } else { log("[media] recording ", source, "... press q to stop") }
        enc = self.video_encoder(k)
        if (k == "zp4") { enc = " -c:v ffv1" }
        // 2>/dev/null hides harmless macOS camera / screen warnings ("not linked into application")
        __media_run("ffmpeg -v quiet -y " + input_part + dur + enc + " " + self.q(recorded) + " 2>/dev/null")
        return self.after_record(target, k, recorded)
    }

    // recording finished: convert to zp3 / zp4, run the AI layer, open the result
    any after_record(self, target, k, recorded) {
        if (!f.exists(recorded)) {
            if (platform.mac) { log("[media] recording failed. Allow Terminal in System Settings > Privacy & Security > Screen Recording / Camera / Microphone") }
            elif (platform.wsl) { log("[media] recording failed. Check Windows Settings > Privacy & security > Camera / Microphone") }
            else { log("[media] recording failed. Screen recording needs an X11 session (Wayland: use a portal recorder), camera needs /dev/video0") }
            return None
        }
        if (k == "zp3" || k == "zp4") {
            self.convert(recorded, k, target)
            f.delete(recorded)
        }
        if (self.use_ai && k != "zp3" && k != "zp4") {
            better = self.enhance(target)
            if (better != target) { f.move(better, target + ".ai." + k) }
        }
        log("[media] recorded: ", target)
        return self.open(target)
    }

    // WSL: Windows' ffmpeg.exe records the real Windows desktop (gdigrab) / camera and mic (dshow)
    any create_windows(self, target, k, recorded, source, seconds, region) {
        list = replace(__media_capture("cd /mnt/c && ffmpeg.exe -hide_banner -list_devices true -f dshow -i dummy 2>&1"), "\r", "")
        cams = __re_groups(list, "\"([^\"]+)\" \\(video\\)")
        mics = __re_groups(list, "\"([^\"]+)\" \\(audio\\)")
        inp = ""
        if (source == "screen") { inp = "-f gdigrab -framerate 30 -draw_mouse 1 -i desktop" }
        elif (source == "region") {
            if (region == None || len(region) != 4) {
                log("[media] region needs [x, y, width, height]")
                return None
            }
            inp = "-f gdigrab -framerate 30 -offset_x " + string(region[0]) + " -offset_y " + string(region[1]) + " -video_size " + string(region[2]) + "x" + string(region[3]) + " -i desktop"
        } elif (source == "camera") {
            if (len(cams) == 0) {
                log("[media] no camera found on Windows")
                return None
            }
            inp = "-f dshow -i " + self.q("video=" + cams[0])
            if (len(mics) > 0) { inp = "-f dshow -i " + self.q("video=" + cams[0] + ":audio=" + mics[0]) }
        } elif (source == "mic") {
            if (len(mics) == 0) {
                log("[media] no microphone found on Windows")
                return None
            }
            inp = "-f dshow -i " + self.q("audio=" + mics[0])
        } else {
            log("[media] unknown source '", source, "'. Choose: screen, region, camera, mic")
            return None
        }
        dur = ""
        if (seconds > 0) {
            dur = " -t " + string(seconds)
            log("[media] recording ", source, " (Windows) for ", seconds, " s -> ", target)
        } else { log("[media] recording ", source, " (Windows)... press q to stop") }
        enc = " -c:v libx264 -preset veryfast -pix_fmt yuv420p -c:a aac"
        if (k == "zp4") { enc = " -c:v ffv1" }
        if (k == "zp3" || source == "mic") { enc = "" }
        full = __re_replace(__media_capture("realpath -m " + self.q(recorded)), "\\s+$", "")
        __media_run("cd /mnt/c && ffmpeg.exe -v quiet -y " + inp + dur + enc + " " + self.q(platform.winpath(full)))
        return self.after_record(target, k, recorded)
    }

    string capture_input(self, source, region) {
        crop = ""
        if (source == "region") {
            if (region == None || len(region) != 4) {
                log("[media] region needs [x, y, width, height]")
                return ""
            }
            crop = " -vf crop=" + string(region[2]) + ":" + string(region[3]) + ":" + string(region[0]) + ":" + string(region[1])
        }
        if (self.mac) {
            if (source == "mic") { return "-f avfoundation -i ':0'" }
            if (source == "camera") { return "-f avfoundation -framerate 30 -i '0:0'" }
            if (source == "screen" || source == "region") {
                list = __media_capture("ffmpeg -f avfoundation -list_devices true -i '' 2>&1")
                found = __re_groups(list, "\\[([0-9]+)\\] Capture screen 0")
                screen = "1"
                if (len(found) > 0) { screen = found[0] }
                return "-f avfoundation -capture_cursor 1 -framerate 30 -i '" + screen + ":0'" + crop
            }
        } else {
            if (source == "mic") { return "-f pulse -i default" }
            if (source == "camera") { return "-f v4l2 -i /dev/video0 -f pulse -i default" }
            if (source == "screen" || source == "region") { return "-f x11grab -framerate 30 -i :0.0 -f pulse -i default" + crop }
        }
        log("[media] unknown source '", source, "'. Choose: screen, region, camera, mic")
        return ""
    }

    // ---------------- AI ----------------
    // sends the file to your API (form field "file"), saves the answer as name_ai.ext
    // Real-ESRGAN (ncnn, runs on the Mac GPU through Metal); downloaded once into ~/.zl/media/ai
    // Upscayl's engine (upscayl-bin: Real-ESRGAN, built for Apple Silicon) inside Upscayl.app
    string upscayl(self) {
        for (app in ["/Applications/Upscayl.app", __zargv_env("HOME", ".") + "/Applications/Upscayl.app"]) {
            if (f.isdir(app)) {
                b = __re_replace(__media_capture("find " + self.q(app) + " -name 'upscayl-bin*' -type f -perm -u+x 2>/dev/null | head -1"), "\\s+$", "")
                m = __re_replace(__media_capture("find " + self.q(app) + " -name '*.param' 2>/dev/null | head -1"), "\\s+$", "")
                if (b != "" && m != "") {
                    self.ai_models = __re_replace(m, "/[^/]*$", "")
                    return b
                }
            }
        }
        return ""
    }

    string ai_tool(self) {
        if (self.mac) {
            b = self.upscayl()
            if (b == "" && __media_capture("command -v brew") != "") {
                log("[media] AI: installing Upscayl's AI engine for Apple Silicon (once): brew install --cask upscayl ...")
                __media_run("brew install --cask upscayl")
                b = self.upscayl()
            }
            if (b != "") { return b }
            log("[media] AI: Upscayl could not be installed, trying the older Real-ESRGAN build")
        }
        dir = __zargv_env("HOME", ".") + "/.zl/media/ai"
        bin = dir + "/realesrgan-ncnn-vulkan"
        self.ai_models = dir + "/models"
        if (f.exists(bin)) { return bin }
        if (!self.mac && __media_capture("command -v realesrgan-ncnn-vulkan") != "") { return "realesrgan-ncnn-vulkan" }
        build = "macos"
        if (!self.mac) { build = "ubuntu" }
        log("[media] AI: downloading the Real-ESRGAN model (once, about 45 MB) ...")
        f.mkdir(dir)
        zip = dir + "/realesrgan.zip"
        if (__media_run("curl -fL --progress-bar -o " + self.q(zip) + " https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/realesrgan-ncnn-vulkan-20220424-" + build + ".zip") != 0) {
            log("[media] AI: download failed (internet?)")
            return ""
        }
        __media_run("cd " + self.q(dir) + " && unzip -oq realesrgan.zip && rm -f realesrgan.zip")
        found = __re_replace(__media_capture("find " + self.q(dir) + " -name realesrgan-ncnn-vulkan -type f | head -1"), "\\s+$", "")
        if (found == "") {
            log("[media] AI: the download did not contain the program")
            return ""
        }
        if (found != bin) {
            src = __re_replace(found, "/[^/]*$", "")
            __media_run("cp -R " + self.q(src) + "/. " + self.q(dir) + "/")
        }
        __media_run("chmod +x " + self.q(bin) + "; xattr -dr com.apple.quarantine " + self.q(dir) + " 2>/dev/null")
        log("[media] AI: ready")
        return bin
    }

    // run Real-ESRGAN from its own folder with its models; when it crashes, try again with
    // small tiles on one thread, then show why it failed
    bool ai_run(self, bin, input, output, model, scale, done = 0, total = 0, start = 0, kind = "png") {
        dir = __re_replace(bin, "/[^/]*$", "")
        logf = self.temp + "/zl-ai.log"
        watch = self.temp + "/zl-ai-watch.sh"
        f.write(watch, "out=$1; done0=$2; total=$3; start=$4; label=$5; log=$6; shift 6\n\"$@\" >\"$log\" 2>&1 &\np=$!\ntrap 'kill $p 2>/dev/null; exit 130' INT TERM\ncols=$(tput cols 2>/dev/null || echo 80)\nwhile kill -0 $p 2>/dev/null; do\n  n=$(ls \"$out\" 2>/dev/null | wc -l | tr -d ' ')\n  d=$((done0 + n)); now=$(date +%s); el=$((now - start)); [ $el -lt 1 ] && el=1\n  pct=0; [ $total -gt 0 ] && pct=$((d * 100 / total)); [ $pct -gt 100 ] && pct=100\n  est=\"-\"; if [ $d -gt 0 ] && [ $total -gt $d ]; then r=$(( (total - d) * el / d )); est=$(printf \"%d:%02d:%02d\" $((r/3600)) $((r/60%60)) $((r%60))); fi\n  fill=$((pct / 5)); bar=\"\"; i=0; while [ $i -lt 20 ]; do if [ $i -lt $fill ]; then bar=\"$bar#\"; else bar=\"$bar-\"; fi; i=$((i+1)); done\n  line=$(printf \"[media] %s [%s] %3d%% %d/%d frames EST: %s\" \"$label\" \"$bar\" $pct $d $total \"$est\")\n  printf \"\\r%s\\033[K\" \"$(printf '%s' \"$line\" | cut -c1-$((cols-1)))\"\n  sleep 1\ndone\nwait $p\n")
        if (start == 0) { start = int(__re_replace(__media_capture("date +%s"), "[^0-9]", "")) }
        base = "cd " + self.q(dir) + " && exec " + self.q(bin) + " -i " + self.q(input) + " -o " + self.q(output) + " -m " + self.q(self.ai_models) + " -n " + self.q(model) + " -s " + string(scale) + " -f " + kind + " -j " + self.ai_threads()
        pre = "sh " + self.q(watch) + " " + self.q(output) + " " + string(done) + " " + string(total) + " " + string(start) + " "
        if (__media_run(pre + "'AI gpu' " + self.q(logf) + " sh -c " + self.q(base)) == 0 && self.ai_made(output)) { return true }
        __print("\n")
        log("[media] AI: the GPU run failed (", __re_replace(__media_capture("tail -1 " + self.q(logf)), "\\s+$", ""), "), trying smaller pieces ...")
        if (__media_run(pre + "'AI gpu' " + self.q(logf) + " sh -c " + self.q(base + " -t 128 -j 1:1:1")) == 0 && self.ai_made(output)) { return true }
        __print("\n")
        log("[media] AI error (", __re_replace(__media_capture("file -b " + self.q(bin)), "\\s+$", ""), "):")
        log(__media_capture("tail -5 " + self.q(logf)))
        return false
    }

    // load : GPU : save threads (reading / writing pictures runs beside the GPU)
    string ai_threads(self) {
        c = __re_replace(__media_capture("sysctl -n hw.ncpu 2>/dev/null || nproc"), "[^0-9]", "")
        int n = 4
        if (c != "") { n = int(c) }
        int io = n / 2
        if (io < 1) { io = 1 }
        return string(io) + ":2:" + string(io)
    }

    // the model to use: the asked one if it is there, else a good one that is there
    string ai_pick(self) {
        have = __media_capture("ls " + self.q(self.ai_models) + " 2>/dev/null")
        if (__re_find(have, "(^|\\n)" + self.ai_model + "(-x[0-9])?\\.param") != "") { return self.ai_model }
        for (m in ["upscayl-lite-4x", "upscayl-standard-4x", "realesrgan-x4plus", "realesr-animevideov3", "high-fidelity-4x", "remacri-4x"]) {
            if (__re_find(have, "(^|\\n)" + m + "(-x[0-9])?\\.param") != "") { return m }
        }
        first = __re_replace(__re_replace(__re_find(have, "[^\\n]+\\.param"), "\\.param$", ""), "-x[0-9]$", "")
        return first
    }

    // how many times a model makes the picture bigger
    int ai_scale(self, model, want) {
        if (__re_find(model, "animevideov3") != "") {
            if (want <= 2) { return 2 }
            if (want <= 3) { return 3 }
        }
        return 4
    }

    bool ai_made(self, output) {
        if (f.isdir(output)) { return len(f.list(output)) > 0 }
        return f.exists(output)
    }

    // make a video bigger and sharper with the local model, 10 seconds at a time
    // (so the disk never fills up); the sound is kept as it is
    string ai_video(self, path) {
        m = self.open(path)
        if (m == None || !m.has_video || m.height <= 0) { return path }
        bin = self.ai_tool()
        if (bin == "") { return path }
        int want = self.height
        if (want <= 0) { want = m.height * 2 }
        model = self.ai_pick()
        if (model == "") {
            log("[media] AI: no model found in ", self.ai_models)
            return path
        }
        int times = (want + m.height - 1) / m.height
        int sc = self.ai_scale(model, times)
        vf = "scale=" + string(m.width * 2) + ":-2:flags=lanczos"
        if (self.height > 0) { vf = "scale=w=" + string(self.width) + ":h=" + string(self.height) + ":force_original_aspect_ratio=decrease:force_divisible_by=2:flags=lanczos" }
        work = self.temp + "/zl-ai-" + string(int(rand() * 1000000000))
        f.mkdir(work)
        __media_run("ffmpeg -nostdin -v error -y -i " + self.q(path) + " -map 0:v:0 -c copy -f segment -segment_time 10 -reset_timestamps 1 " + self.q(work + "/seg%05d.mkv"))
        segs = __re_split(__re_replace(__media_capture("ls " + self.q(work) + "/seg*.mkv 2>/dev/null"), "\\s+$", ""), "\n")
        if (len(segs) == 0 || segs[0] == "") {
            log("[media] AI: could not read the video")
            f.delete(work, true)
            return path
        }
        float fps = m.fps
        if (fps <= 0.0) { fps = 30.0 }
        rate = " -fps_mode passthrough"
        if (self.fps > 0 && float(self.fps) < fps) {
            fps = float(self.fps)
            rate = " -vf fps=" + string(self.fps)
        }
        log("[media] AI: ", model, "  ", m.width, "x", m.height, " -> x", sc, ", ", len(segs), " parts of 10 s   Ctrl+C stops")
        list = ""
        int total = int(m.duration * fps + 0.5)
        int start = int(__re_replace(__media_capture("date +%s"), "[^0-9]", ""))
        int done = 0
        int i = 0
        for (seg in segs) {
            fin = work + "/in"
            fout = work + "/out"
            f.mkdir(fin)
            f.mkdir(fout)
            __media_run("ffmpeg -nostdin -v error -y -i " + self.q(seg) + rate + " " + self.q(fin + "/%06d.bmp"))
            if (!self.ai_run(bin, fin, fout, model, sc, done, total, start, "jpg")) {
                log("[media] AI: the model does not run on this Mac, using the original")
                f.delete(work, true)
                return path
            }
            done = done + len(f.list(fout))
            part = work + "/up" + substr(string(100000 + i), 1, 6) + ".mp4"
            __media_run("ffmpeg -nostdin -v error -y -framerate " + string(fps) + " -i " + self.q(fout + "/%06d.jpg") + " -vf " + self.q(vf) + " -pix_fmt yuv420p" + self.video_encoder("mp4") + " " + self.q(part))
            f.delete(fin, true)
            f.delete(fout, true)
            f.delete(seg)
            if (!f.exists(part)) {
                __print("\n")
                log("[media] AI: the model failed on part ", i + 1, ", using the original")
                f.delete(work, true)
                return path
            }
            list = list + "file '" + part + "'\n"
            i += 1
        }
        __print("\n")
        f.write(work + "/list.txt", list)
        out = __re_replace(path, "(\\.[A-Za-z0-9]+)$", "_ai.mp4")
        __media_run("ffmpeg -nostdin -v error -y -f concat -safe 0 -i " + self.q(work + "/list.txt") + " -i " + self.q(path) + " -map 0:v -map 1:a? -c:v copy -c:a aac -b:a 256k -shortest " + self.q(out))
        f.delete(work, true)
        if (!f.exists(out)) { return path }
        log("[media] AI: improved -> ", out)
        return out
    }

    // a single picture
    string ai_image(self, path) {
        bin = self.ai_tool()
        if (bin == "") { return path }
        out = __re_replace(path, "(\\.[A-Za-z0-9]+)$", "_ai.png")
        keep = self.ai_model
        if (self.ai_model == "realesr-animevideov3") { self.ai_model = "realesrgan-x4plus" }
        model = self.ai_pick()
        self.ai_model = keep
        self.ai_run(bin, path, out, model, self.ai_scale(model, 4))
        if (!f.exists(out)) { return path }
        log("[media] AI: improved -> ", out)
        return out
    }

    string enhance(self, path) {
        if (self.api == "") {
            if (__re_find(__lower(path), "\\.(png|jpe?g|webp|bmp)$") != "") { return self.ai_image(path) }
            return self.ai_video(path)
        }
        out = __re_replace(path, "(\\.[A-Za-z0-9]+)$", "_ai$1")
        auth = ""
        if (self.api_key != "") { auth = " -H " + self.q("Authorization: Bearer " + self.api_key) }
        log("[media] AI: sending ", path, " ...")
        code = __media_run("curl -sf --max-time 1800 -X POST" + auth + " -F " + self.q("file=@" + path) + " " + self.q(self.api) + " -o " + self.q(out))
        if (code != 0 || !f.exists(out) || f.size(out) == 0) {
            log("[media] AI: the API did not answer, using the original")
            return path
        }
        log("[media] AI: improved -> ", out)
        return out
    }
}
)ZLMEDIA"},
  {"zgraphics",R"ZLGFX(_struct color {
    int r = 0
    int g = 0
    int b = 0
    int a = 255
}

module Zgraphics {
    __construct__(self, width, height) {
        self.width = width
        self.height = height
        self.buffer = buffer_alloc(width * height * 4)
        window_open(width, height, "ZGraphics2D")
    }

    void pixel(self, x, y, r, g, b) {
        if (x >= 0 && x < self.width && y >= 0 && y < self.height) {
            index = (y * self.width + x) * 4
            buffer_write_u8(self.buffer, index, r)
            buffer_write_u8(self.buffer, index + 1, g)
            buffer_write_u8(self.buffer, index + 2, b)
            buffer_write_u8(self.buffer, index + 3, 255)
        }
    }

    void clear(self, r, g, b) {
        int x = 0
        int y = 0
        for (y = 0; y < self.height; y++) {
            for (x = 0; x < self.width; x++) {
                self.pixel(x, y, r, g, b)
            }
        }
    }

    void rect(self, x, y, w, h, r, g, b) {
        int ix = 0
        int iy = 0
        for (iy = y; iy < y + h; iy++) {
            for (ix = x; ix < x + w; ix++) {
                self.pixel(ix, iy, r, g, b)
            }
        }
    }

    void present(self) {
        window_present(self.buffer, self.width, self.height)
    }

    bool running(self) {
        return window_running()
    }

    void destroy(self) {
        buffer_free(self.buffer)
    }
}

module ZWidget {
    __construct__(self, app, id) {
        self.app = app
        self.id = id
    }

    any cget(self, name) { return __ui_get(self.app, self.id, name) }
    void configure(self, name, value) { __ui_set(self.app, self.id, name, value) }

    any get(self) {
        k = __ui_get(self.app, self.id, "kind")
        if (k == "entry" || k == "textbox" || k == "label" || k == "button") { return __ui_get(self.app, self.id, "text") }
        if (k == "checkbox" || k == "switch" || k == "radio") { return __ui_get(self.app, self.id, "checked") }
        if (k == "optionmenu") {
            opts = __ui_get(self.app, self.id, "options")
            if (len(opts) == 0) { return "" }
            return opts[int(__ui_get(self.app, self.id, "value"))]
        }
        return __ui_get(self.app, self.id, "value")
    }

    void set(self, value) {
        k = __ui_get(self.app, self.id, "kind")
        if (k == "entry" || k == "textbox" || k == "label" || k == "button") { __ui_set(self.app, self.id, "text", string(value)) }
        elif (k == "checkbox" || k == "switch" || k == "radio") { __ui_set(self.app, self.id, "checked", value) }
        elif (k == "optionmenu") {
            opts = __ui_get(self.app, self.id, "options")
            int i = 0
            for (o in opts) {
                if (o == string(value)) { __ui_set(self.app, self.id, "value", i) }
                i += 1
            }
        } else { __ui_set(self.app, self.id, "value", value) }
    }

    string text(self) { return __ui_get(self.app, self.id, "text") }
    void set_text(self, t) { __ui_set(self.app, self.id, "text", string(t)) }
    bool clicked(self) { return __ui_get(self.app, self.id, "clicks") > 0 }
    bool pressed(self) { return __ui_get(self.app, self.id, "pressed") }   // mouse button held down on it
    bool changed(self) { return __ui_get(self.app, self.id, "changes") > 0 }
    void command(self, fn) { __ui_set(self.app, self.id, "command", fn) }
    void hide(self) { __ui_set(self.app, self.id, "visible", false) }
    void show(self) { __ui_set(self.app, self.id, "visible", true) }
    void enable(self) { __ui_set(self.app, self.id, "enabled", true) }
    void disable(self) { __ui_set(self.app, self.id, "enabled", false) }
    void focus(self) { __ui_set(self.app, self.id, "focus", true) }
    void move(self, x, y) {
        __ui_set(self.app, self.id, "x", x)
        __ui_set(self.app, self.id, "y", y)
    }
    void size(self, w, h) {
        __ui_set(self.app, self.id, "width", w)
        __ui_set(self.app, self.id, "height", h)
    }
    void color(self, c) { __ui_set(self.app, self.id, "color", c) }
    void hover_color(self, c) { __ui_set(self.app, self.id, "hover_color", c) }
    void text_color(self, c) { __ui_set(self.app, self.id, "text_color", c) }
    void border_color(self, c) { __ui_set(self.app, self.id, "border_color", c) }
    void bg_color(self, c) { __ui_set(self.app, self.id, "bg_color", c) }
    void radius(self, r) { __ui_set(self.app, self.id, "radius", r) }
    void font(self, size, bold = false) {
        __ui_set(self.app, self.id, "font", size)
        __ui_set(self.app, self.id, "bold", bold)
    }
    void options(self, list) { __ui_set(self.app, self.id, "options", list) }
    void destroy(self) { __ui_remove(self.app, self.id) }

    void clear(self) { __ui_draw(self.app, self.id, "clear") }
    void rect(self, x, y, w, h, clr, radius = 0) { __ui_draw(self.app, self.id, "rect", clr, x, y, w, h, radius) }
    void circle(self, x, y, rad, clr) { __ui_draw(self.app, self.id, "circle", clr, x, y, rad) }
    void ring(self, x, y, rad, width, clr) { __ui_draw(self.app, self.id, "ring", clr, x, y, rad, width) }
    void polygon(self, points, clr) { __ui_draw(self.app, self.id, "poly", clr, points) }
    void line(self, x1, y1, x2, y2, clr, width = 1) { __ui_draw(self.app, self.id, "line", clr, x1, y1, x2, y2, width) }
    void lines(self, points, clr, width = 1, closed = false) {
        int k = 0
        if (closed) { k = 1 }
        __ui_draw(self.app, self.id, "lines", clr, width, k, points)
    }
    void write(self, t, x, y, clr, size = 14, bold = false, align = "left") {
        int b = 0
        if (bold) { b = 1 }
        int a = 0
        if (align == "center") { a = 1 }
        if (align == "right") { a = 2 }
        __ui_draw(self.app, self.id, "text", clr, string(t), x, y, size, b, a)
    }
    // draw a picture inside a canvas: w / h = 0 keeps the natural size
    void image(self, path, x, y, w = 0, h = 0, opacity = 1) { __ui_draw(self.app, self.id, "image", "#000000", zgraphics.fetch(path), x, y, w, h, opacity) }
    // image widgets: change the picture, size by factors, layer, transparency
    void source(self, path) { __ui_set(self.app, self.id, "text", zgraphics.fetch(path)) }
    void scale(self, sx, sy = None) {
        if (sy == None) { sy = sx }
        n = __ui_image_size(__ui_get(self.app, self.id, "text"))
        __ui_set(self.app, self.id, "width", n[0] * sx)
        __ui_set(self.app, self.id, "height", n[1] * sy)
    }
    void zindex(self, z) { __ui_set(self.app, self.id, "z", z) }
    void opacity(self, o) { __ui_set(self.app, self.id, "opacity", o) }
    any click_pos(self) { return [__ui_get(self.app, self.id, "click_x"), __ui_get(self.app, self.id, "click_y")] }
}

// ---- move_to + tween (smooth movement, like Roblox TweenService) ----
//   tw = zgraphics.tween(1, "quad", "out")        // time, style, direction, repeat, reverses, delay
//   zgraphics.move_to(box, [300, 120], tw)         // pixel position
//   zgraphics.gridsize(40)                         // cell size of the grid (px)
//   zgraphics.move_to(box, zgraphics.grid(3, 2), tw)   // grid cell (column 3, row 2)
//   zgraphics.move_to(box, other_widget, 0.5)      // where another widget is (0.5 s)
//   zgraphics.move_to(box, [10, 10])               // no tween: jumps there at once
// Styles: linear sine quad cubic quart quint exponential circular back bounce elastic
// Directions: in out inout.  repeat: extra times (-1 = forever).  reverses: go back after.

module ZTweenInfo {
    __construct__(self, time, style, direction, repeat, reverses, delay) {
        self.time = float(time)
        self.style = __re_replace(string(style), "^.*\\.", "").lower()
        self.direction = __re_replace(string(direction), "^.*\\.", "").lower()
        self.repeat = int(repeat)
        self.reverses = reverses
        self.delay = float(delay)
    }
}

module ZGridCell {
    __construct__(self, col, row) {
        self.col = col
        self.row = row
    }
}

module ZTweenRun {
    __construct__(self, obj, x0, y0, x1, y1, info) {
        self.obj = obj
        self.x0 = x0
        self.y0 = y0
        self.x1 = x1
        self.y1 = y1
        self.info = info
        self.start = __media_now()
        self.paused_at = 0.0
        self.state = "playing"
    }

    // move the object for the current time; false when finished
    bool step(self) {
        if (self.state != "playing") { return self.state == "paused" }
        info = self.info
        el = __media_now() - self.start
        float one = info.time
        if (one <= 0.0) { one = 0.000001 }
        float cycle = info.delay + one
        if (info.reverses) { cycle = info.delay + one * 2.0 }
        k = int(floor(el / cycle))
        if (info.repeat >= 0 && k > info.repeat) {
            if (info.reverses) { zgraphics.place(self.obj, self.x0, self.y0) }
            else { zgraphics.place(self.obj, self.x1, self.y1) }
            self.state = "completed"
            return false
        }
        float inside = el - float(k) * cycle - info.delay
        float t = 0.0
        if (inside > 0.0) {
            if (inside < one) { t = inside / one }
            else { t = 1.0 - (inside - one) / one }
        }
        if (t > 1.0) { t = 1.0 }
        if (t < 0.0) { t = 0.0 }
        a = zgraphics.ease(info.style, info.direction, t)
        zgraphics.place(self.obj, self.x0 + (self.x1 - self.x0) * a, self.y0 + (self.y1 - self.y0) * a)
        return true
    }

    void pause(self) {
        if (self.state == "playing") {
            self.state = "paused"
            self.paused_at = __media_now()
        }
    }
    void play(self) {
        if (self.state == "paused") {
            self.start = self.start + (__media_now() - self.paused_at)
            self.state = "playing"
        }
    }
    void cancel(self) { self.state = "cancelled" }
    bool done(self) { return self.state == "completed" || self.state == "cancelled" }

    // wait here until the movement is finished (the window keeps drawing)
    void wait(self) {
        while (!self.done()) {
            if (typeof(self.obj) == "ZWidget") {
                zgraphics.step()
                if (!__ui_update(self.obj.app)) { self.cancel() }
            } else {
                zgraphics.step()
                sleep(0.016)
            }
        }
    }
}

module ZApp {
    __construct__(self, width, height, title) {
        self.width = width
        self.height = height
        self.h = __ui_open(width, height, title)
        zgraphics.current = self
    }

    any add(self, kind, x, y, w, h, text, command) {
        id = __ui_add(self.h, kind, x, y, w, h, text)
        if (command != None) { __ui_set(self.h, id, "command", command) }
        return ZWidget(self.h, id)
    }

    any label(self, text, x, y, w = 0, h = 0) { return self.add("label", x, y, w, h, text, None) }
    any button(self, text, x, y, command = None, w = 0, h = 0) { return self.add("button", x, y, w, h, text, command) }
    any entry(self, x, y, w = 140, placeholder = "", command = None) {
        e = self.add("entry", x, y, w, 0, "", command)
        __ui_set(self.h, e.id, "placeholder", placeholder)
        return e
    }
    any password(self, x, y, w = 140, placeholder = "") {
        e = self.entry(x, y, w, placeholder)
        __ui_set(self.h, e.id, "password", true)
        return e
    }
    any textbox(self, x, y, w = 200, h = 150) { return self.add("textbox", x, y, w, h, "", None) }
    any checkbox(self, text, x, y, command = None) { return self.add("checkbox", x, y, 0, 0, text, command) }
    any switch(self, text, x, y, command = None) { return self.add("switch", x, y, 0, 0, text, command) }
    any radio(self, text, x, y, group = 1, command = None) {
        r = self.add("radio", x, y, 0, 0, text, command)
        __ui_set(self.h, r.id, "group", group)
        return r
    }
    any slider(self, x, y, w = 200, start = 0, end = 100, command = None, steps = 0) {
        s = self.add("slider", x, y, w, 0, "", command)
        __ui_set(self.h, s.id, "min", start)
        __ui_set(self.h, s.id, "max", end)
        __ui_set(self.h, s.id, "value", start)
        __ui_set(self.h, s.id, "steps", steps)
        return s
    }
    any progressbar(self, x, y, w = 200) {
        p = self.add("progressbar", x, y, w, 0, "", None)
        __ui_set(self.h, p.id, "max", 1)
        return p
    }
    any optionmenu(self, options, x, y, w = 140, command = None) {
        m = self.add("optionmenu", x, y, w, 0, "", command)
        __ui_set(self.h, m.id, "options", options)
        return m
    }
    any frame(self, x, y, w, h) { return self.add("frame", x, y, w, h, "", None) }
    any canvas(self, x, y, w, h, command = None) { return self.add("canvas", x, y, w, h, "", command) }
    // a picture (png; jpg/gif/webp... converted with sips or ffmpeg); w / h = 0 keep the natural size
    any image(self, path, x, y, w = 0, h = 0, z = 0) {
        im = self.add("image", x, y, w, h, zgraphics.fetch(path), None)
        __ui_set(self.h, im.id, "z", z)
        return im
    }

    void theme(self, mode, accent = "") { __ui_theme(self.h, mode, accent) }
    void bg(self, c) { __ui_theme(self.h, "", "", c) }
    bool update(self) {
        zgraphics.step()
        return __ui_update(self.h)
    }
    void run(self) {
        while (self.update()) { }
    }
    any mouse(self) { return __ui_mouse(self.h) }
    void close(self) { __ui_close(self.h) }
}

module zgraphics {
    __construct__(self) {
        self.ready = true
        self.current = None
        self.active = []
        self.cell_w = 32.0
        self.cell_h = 32.0
        self.grid_x = 0.0
        self.grid_y = 0.0
    }

    // ---- images ----
    //   img = zgraphics.image("kedi.png", [100, 50])               natural size at a position
    //   img = zgraphics.image("kedi.png", zgraphics.grid(2, 1), [0.5, 0.5], 3)   grid cell, half size, layer 3
    //   img = zgraphics.image("https://.../a.png", [0, 0], 2)       downloaded once to ~/.zl/images
    // scaling: a number or [x, y] factors.  zoffset: layer (higher is drawn on top).
    // The result is a widget: move_to, move, hide, show, source, scale, zindex, opacity, destroy.
    any image(self, path, where = None, scaling = 1, zoffset = 0) {
        if (self.current == None) {
            log("[zgraphics] open a window first: app = zgraphics.App(...)")
            return None
        }
        local = self.fetch(path)
        p = [0.0, 0.0]
        if (where != None) { p = self.target(where) }
        n = __ui_image_size(local)
        float sx = 1.0
        float sy = 1.0
        if (typeof(scaling) == "array") {
            sx = float(scaling[0])
            sy = float(scaling[1])
        } else {
            sx = float(scaling)
            sy = float(scaling)
        }
        w = 0.0
        h = 0.0
        if (n[0] > 0) {
            w = n[0] * sx
            h = n[1] * sy
        }
        return self.current.image(local, p[0], p[1], w, h, zoffset)
    }

    // size of a picture in pixels: [w, h]  ([0, 0] if it cannot be read)
    array image_size(self, path) { return __ui_image_size(self.fetch(path)) }

    string q(self, s) { return "'" + replace(s, "'", "'\\''") + "'" }

    // a web address is downloaded once into ~/.zl/images and its local path returned ("" if it fails);
    // anything else is returned as it is
    string fetch(self, link, name = "") {
        if (!__re_test(string(link), "^https?://")) { return link }
        dir = __media_capture("printf %s \"$HOME\"") + "/.zl/images"
        f.mkdir(dir)
        n = name
        if (n == "") { n = __re_replace(__re_replace(link, "^https?://", ""), "[^A-Za-z0-9._-]", "_") }
        local = dir + "/" + n
        if (f.exists(local) && f.size(local) > 0) { return local }
        __media_run("curl -sfL --max-time 30 -A 'ZL-zgraphics/1.0 (https://github.com/kedy952-cpu/zl)' -o " + self.q(local + ".part") + " " + self.q(link))
        if (!f.exists(local + ".part")) { return "" }
        f.move(local + ".part", local)
        return local
    }

    // Roblox TweenInfo.new(time, EasingStyle, EasingDirection, RepeatCount, Reverses, DelayTime)
    any tween(self, time = 1, style = "quad", direction = "out", repeat = 0, reverses = false, delay = 0) {
        return ZTweenInfo(time, style, direction, repeat, reverses, delay)
    }
    any TweenInfo(self, time = 1, style = "quad", direction = "out", repeat = 0, reverses = false, delay = 0) {
        return ZTweenInfo(time, style, direction, repeat, reverses, delay)
    }

    // grid: cell size and where the grid starts
    void gridsize(self, w, h = 0, x = 0, y = 0) {
        self.cell_w = float(w)
        self.cell_h = float(w)
        if (h != 0) { self.cell_h = float(h) }
        self.grid_x = float(x)
        self.grid_y = float(y)
    }
    any grid(self, col, row) { return ZGridCell(col, row) }

    // position of a widget (or any object with x / y)
    array pos(self, obj) {
        if (typeof(obj) == "ZWidget") { return [float(obj.cget("x")), float(obj.cget("y"))] }
        return [float(obj.x), float(obj.y)]
    }
    void place(self, obj, x, y) {
        if (typeof(obj) == "ZWidget") { obj.move(x, y) }
        else {
            obj.x = x
            obj.y = y
        }
    }

    // [x, y], zgraphics.grid(col, row) or another widget -> [x, y] in pixels
    array target(self, where) {
        k = typeof(where)
        if (k == "ZGridCell") { return [self.grid_x + float(where.col) * self.cell_w, self.grid_y + float(where.row) * self.cell_h] }
        if (k == "array") { return [float(where[0]), float(where[1])] }
        return self.pos(where)
    }

    // move an object; with a tween it glides there (returns the running tween:
    //   .wait()  .pause()  .play()  .cancel()  .done())
    any move_to(self, obj, where, tw = None) {
        p = self.target(where)
        k = typeof(tw)
        if (tw == None || (k != "ZTweenInfo" && float(tw) <= 0.0)) {
            self.place(obj, p[0], p[1])
            return ZTweenRun(obj, p[0], p[1], p[0], p[1], ZTweenInfo(0, "linear", "in", 0, false, 0))
        }
        info = None
        if (k == "ZTweenInfo") { info = tw }
        else { info = ZTweenInfo(tw, "quad", "out", 0, false, 0) }
        // a new movement of the same widget replaces the old one (like Roblox)
        if (typeof(obj) == "ZWidget") {
            for (r in self.active) {
                if (typeof(r.obj) == "ZWidget" && r.obj.id == obj.id && r.obj.app == obj.app) { r.cancel() }
            }
        }
        now = self.pos(obj)
        r = ZTweenRun(obj, now[0], now[1], p[0], p[1], info)
        self.active.add(r)
        r.step()
        return r
    }

    // advance every running tween (app.update() / app.run() call this)
    void step(self) {
        if (len(self.active) == 0) { return }
        left = []
        for (r in self.active) {
            if (r.step()) { left.add(r) }
        }
        self.active = left
    }

    float sin(self, x) {
        float pi = 3.141592653589793
        float v = float(x)
        v = v - floor(v / (2.0 * pi)) * 2.0 * pi
        if (v > pi) { v = v - 2.0 * pi }
        float x2 = v * v
        return v * (1.0 - x2 / 6.0 * (1.0 - x2 / 20.0 * (1.0 - x2 / 42.0 * (1.0 - x2 / 72.0 * (1.0 - x2 / 110.0 * (1.0 - x2 / 156.0))))))
    }
    float pow2(self, x) { return exp(float(x) * 0.6931471805599453) }

    float bounce_out(self, t) {
        float x = float(t)
        float n = 7.5625
        float d = 2.75
        if (x < 1.0 / d) { return n * x * x }
        if (x < 2.0 / d) {
            x = x - 1.5 / d
            return n * x * x + 0.75
        }
        if (x < 2.5 / d) {
            x = x - 2.25 / d
            return n * x * x + 0.9375
        }
        x = x - 2.625 / d
        return n * x * x + 0.984375
    }

    // "in" curve of a style, t from 0 to 1
    float ease_in(self, style, t) {
        float x = float(t)
        if (style == "linear") { return x }
        if (style == "sine") { return 1.0 - self.sin(x * 1.5707963267948966 + 1.5707963267948966) }
        if (style == "quad") { return x * x }
        if (style == "cubic") { return x * x * x }
        if (style == "quart") { return x * x * x * x }
        if (style == "quint") { return x * x * x * x * x }
        if (style == "exponential" || style == "expo") {
            if (x <= 0.0) { return 0.0 }
            return self.pow2(10.0 * x - 10.0)
        }
        if (style == "circular" || style == "circ") { return 1.0 - sqrt(1.0 - x * x) }
        if (style == "back") { return 2.70158 * x * x * x - 1.70158 * x * x }
        if (style == "elastic") {
            if (x <= 0.0) { return 0.0 }
            if (x >= 1.0) { return 1.0 }
            return 0.0 - self.pow2(10.0 * x - 10.0) * self.sin((x * 10.0 - 10.75) * 2.0943951023931953)
        }
        if (style == "bounce") { return 1.0 - self.bounce_out(1.0 - x) }
        log("[zgraphics] unknown tween style '", style, "', using linear")
        return x
    }

    float ease(self, style, direction, t) {
        float x = float(t)
        if (direction == "in") { return self.ease_in(style, x) }
        if (direction == "inout") {
            if (x < 0.5) { return self.ease_in(style, x * 2.0) / 2.0 }
            return 1.0 - self.ease_in(style, 2.0 - x * 2.0) / 2.0
        }
        return 1.0 - self.ease_in(style, 1.0 - x)
    }
    any App(self, width = 500, height = 400, title = "ZL") { return ZApp(width, height, title) }
    any window(self, width = 500, height = 400, title = "ZL") { return ZApp(width, height, title) }
}
)ZLGFX"},
  {"url",R"ZLURL(#import { platform }
// =====================================================================
//  url — internet and repositories
//
//    rep = repo("https://github.com/kullanici/proje")   // repository: clone / open
//    rep.add("not.txt")                                 // add a file (copies it in)
//    rep.remove("eski.txt")                             // take a file out
//    rep.save("mesaj")                                  // commit + push
//    request("https://site.com/veri.csv")               // download a file
//    metin = url.get("https://site.com/api")            // read a page as text
//    veri = url.json("https://site.com/api.json")       // read JSON as ZL values
//    request("youtube.com", "indir/", "lofi")           // search a site, download the first hit
//    bulunan = url.search("huggingface", "turkish")     // search: youtube, soundcloud,
//    url.show(bulunan)                                  //   huggingface, hf-datasets, github, wikipedia
//    bulunan[0].download("modeller/")
//
//  Uses git and curl (both come with macOS); YouTube/SoundCloud use yt-dlp (installed on first use).
// =====================================================================

module ZRepo {
    __construct__(self, address, folder) {
        self.address = address
        self.folder = folder
    }

    string q(self, s) { return "'" + replace(s, "'", "'\\''") + "'" }

    // run a git command inside the repository; returns its output
    string git(self, args) {
        return __media_capture("git -C " + self.q(self.folder) + " " + args + " 2>&1")
    }

    bool ok(self, args) {
        return __media_run("git -C " + self.q(self.folder) + " " + args + " >/dev/null 2>&1") == 0
    }

    // where a file of the repository is on this computer
    string path(self, name = "") {
        if (name == "") { return self.folder }
        return self.folder + "/" + name
    }

    // add a file or folder. A path outside the repository is copied in first
    // (as `target`, or with its own name). Then it is staged for the next save.
    bool add(self, thing, target = "") {
        name = target
        inside = substr(thing, 0, len(self.folder) + 1) == self.folder + "/"
        if (f.exists(thing) && !inside) {
            if (name == "") { name = __re_replace(thing, "^.*/", "") }
            dest = self.path(name)
            if (f.exists(dest)) { f.delete(dest, true) }
            f.mkdir(__re_replace(dest, "/[^/]*$", ""))
            f.copy(thing, dest)
        } else {
            if (name == "") { name = thing }
            if (inside) { name = substr(thing, len(self.folder) + 1) }
        }
        if (!f.exists(self.path(name))) {
            log("[url] not found: ", thing)
            return false
        }
        if (!self.ok("add -- " + self.q(name))) {
            log("[url] git add failed: ", self.git("add -- " + self.q(name)))
            return false
        }
        log("[url] added: ", name)
        return true
    }

    // write text into a file of the repository and add it
    bool write(self, name, text) {
        f.write(self.path(name), text)
        return self.add(name)
    }

    string read(self, name) { return f.read(self.path(name)) }

    // take a file or folder out of the repository (and off the disk)
    bool remove(self, name) {
        if (!f.exists(self.path(name))) {
            log("[url] not in the repository: ", name)
            return false
        }
        if (!self.ok("rm -r -q -- " + self.q(name))) {
            f.delete(self.path(name), true)
            self.ok("add -A -- " + self.q(name))
        }
        log("[url] removed: ", name)
        return true
    }

    // files of the repository
    array list(self) {
        out = []
        for (line in __re_split(self.git("ls-files"), "\n")) {
            if (line != "") { out.add(line) }
        }
        return out
    }

    bool has(self, name) { return f.exists(self.path(name)) }

    string status(self) { return self.git("status --short") }

    // record the changes with a message
    bool commit(self, message = "Update from ZL") {
        self.ok("add -A")
        if (self.status() == "") {
            log("[url] nothing to save")
            return true
        }
        if (!self.ok("commit -q -m " + self.q(message))) {
            log("[url] commit failed: ", self.git("commit -q -m " + self.q(message)))
            return false
        }
        log("[url] saved: ", message)
        return true
    }

    // send to the server (needs permission: git login / GitHub token)
    bool push(self) {
        if (!self.ok("push -q -u origin HEAD")) {
            log("[url] push failed: ", self.git("push -q -u origin HEAD"))
            return false
        }
        log("[url] pushed to ", self.address)
        return true
    }

    bool pull(self) {
        out = self.git("pull -q --ff-only")
        if (__re_find(__lower(out), "error|fatal") != "") {
            log("[url] pull failed: ", out)
            return false
        }
        return true
    }

    // commit + push in one step
    bool save(self, message = "Update from ZL") {
        if (!self.commit(message)) { return false }
        if (self.address == "" || self.git("remote") == "") { return true }
        return self.push()
    }

    array history(self, count = 10) {
        out = []
        for (line in __re_split(self.git("log --oneline -n " + string(count)), "\n")) {
            if (line != "") { out.add(line) }
        }
        return out
    }

    string branch(self) { return __re_replace(self.git("rev-parse --abbrev-ref HEAD"), "\\s+", "") }

    bool switch(self, name) {
        if (self.ok("switch -q " + self.q(name))) { return true }
        return self.ok("switch -q -c " + self.q(name))
    }

    void info(self) {
        log("--- repository: ", self.address, " ---")
        log(" folder: ", self.folder)
        log(" branch: ", self.branch(), ", files: ", len(self.list()))
        st = self.status()
        if (st != "") { log(" changes:\n", st) }
    }
}

// one search result: r.site, r.title, r.link, r.id, r.about; r.download("folder/")
module ZFound {
    __construct__(self, site, title, link, id, about) {
        self.site = site
        self.title = title
        self.link = link
        self.id = id
        self.about = about
    }

    string download(self, target = "") { return url.download(self, target) }
}

module url {
    __construct__(self) {
        self.headers = []
        self.timeout = 120
        self.agent = "ZL-url/1.0"
        self.lang = "en"
        self.only = ""
    }

    string q(self, s) { return "'" + replace(s, "'", "'\\''") + "'" }

    // extra header for every request, e.g. url.header("Authorization: Bearer TOKEN")
    void header(self, line) { self.headers.add(line) }

    string curl(self) {
        c = "curl -sSL --max-time " + string(self.timeout) + " -A " + self.q(self.agent)
        for (h in self.headers) { c = c + " -H " + self.q(h) }
        return c
    }

    // open a repository: a web address is cloned (once) into `folder`
    // (default: a folder with the repository's name next to your program);
    // a local folder is opened, and made a repository if it is not one yet
    any repo(self, address, folder = "") {
        if (__media_capture("command -v git") == "") {
            if (platform.mac) { log("[url] git is needed: xcode-select --install") }
            else { log("[url] git is needed: ", platform.hint("git")) }
            return None
        }
        dir = folder
        remote = __re_find(address, "^(https?|git|ssh|file)://|^[^/]+@[^/]+:") != ""
        if (dir == "") {
            if (remote) { dir = __re_replace(__re_replace(address, "/+$", ""), "^.*/|\\.git$", "") }
            else { dir = address }
        }
        if (f.isdir(dir + "/.git")) {
            return ZRepo(address, __re_replace(__media_capture("cd " + self.q(dir) + " && pwd -P"), "\\s+$", ""))
        }
        if (remote) {
            log("[url] cloning ", address, " ...")
            if (__media_run("git clone -q " + self.q(address) + " " + self.q(dir)) != 0) {
                log("[url] could not clone ", address, " (wrong address, or private: gh auth login)")
                log("[url] working locally in '", dir, "'; save() will push there once it exists")
                f.mkdir(dir)
                __media_run("git -C " + self.q(dir) + " init -q")
                __media_run("git -C " + self.q(dir) + " remote add origin " + self.q(address) + " 2>/dev/null")
            }
        } else {
            f.mkdir(dir)
            __media_run("git -C " + self.q(dir) + " init -q")
            log("[url] new repository: ", dir)
        }
        return ZRepo(address, __re_replace(__media_capture("cd " + self.q(dir) + " && pwd -P"), "\\s+$", ""))
    }

    // download something; returns where it was saved ("" if it failed)
    //   request("https://site.com/veri.csv")              a file
    //   request("https://site.com/veri.csv", "indir/")    into a folder
    //   request("https://youtube.com/watch?v=...")        a video (yt-dlp)
    //   request("https://huggingface.co/gpt2", "model/")  a whole model
    //   request("https://github.com/kisi/proje")          a repository (clone)
    //   request("youtube.com", "indir/", "lofi müzik")    SEARCH, download the first result
    //   request("youtube:lofi müzik", "indir/")           the same, short
    //   request(bulunan[2], "indir/")                     a result from url.search
    string request(self, link, target = "", find = "") {
        if (typeof(link) != "string") { return self.download(link, target) }
        where = link
        what = find
        if (what == "" && __re_find(link, "^[A-Za-z][A-Za-z.-]*:[^/]") != "") {
            where = __re_replace(link, ":.*$", "")
            what = __re_replace(link, "^[^:]*:", "")
        }
        if (what != "") {
            found = self.search(where, what, 1)
            if (len(found) == 0) {
                log("[url] nothing found for '", what, "' on ", where)
                return ""
            }
            log("[url] found: ", found[0].title)
            return self.download(found[0], target)
        }
        s = self.site(link)
        if ((s == "youtube" || s == "soundcloud") && __re_find(link, "^https?://") != "") { return self.media(link, target) }
        if (s == "huggingface" || s == "hf-datasets") {
            path = __re_replace(__re_replace(link, "^.*huggingface\\.co/", ""), "[?#].*$|/+$", "")
            if (__re_find(path, "/(resolve|blob|tree)/|^(api|spaces|docs|search|models$|datasets$)") == "") {
                return self.hf(__re_replace(path, "^datasets/", ""), s == "hf-datasets", target)
            }
            link = replace(link, "/blob/", "/resolve/")
        }
        if (s == "github") {
            if (__re_find(link, "github\\.com/[^/?#]+/[^/?#]+/?$") != "") {
                return self.download(ZFound("github", "", link, __re_replace(__re_replace(link, "^.*github\\.com/|/+$", ""), "\\.git$", ""), ""), target)
            }
            if (__re_find(link, "github\\.com/.*/blob/") != "") {
                link = replace(replace(link, "github.com/", "raw.githubusercontent.com/"), "/blob/", "/")
            }
        }
        dest = target
        name = __re_replace(__re_replace(link, "[?#].*$", ""), "^.*/", "")
        if (name == "") { name = "index.html" }
        if (dest == "") { dest = name }
        if (f.isdir(dest) || __re_find(dest, "/$") != "") {
            f.mkdir(dest)
            dest = __re_replace(dest, "/+$", "") + "/" + name
        }
        parent = __re_replace(dest, "/[^/]*$", "")
        if (parent != dest && parent != "") { f.mkdir(parent) }
        if (__media_run(self.curl() + " -f -o " + self.q(dest) + " " + self.q(link)) != 0 || !f.exists(dest)) {
            log("[url] download failed: ", link)
            return ""
        }
        log("[url] downloaded ", link, " -> ", dest, " (", f.size(dest), " bytes)")
        return dest
    }

    // which searchable site a link / name means ("" = an ordinary site)
    string site(self, link) {
        l = __lower(link)
        if (__re_find(l, "youtube|youtu\\.be|^yt$") != "") { return "youtube" }
        if (__re_find(l, "soundcloud|^sc$") != "") { return "soundcloud" }
        if (__re_find(l, "huggingface|^hf") != "") {
            if (__re_find(l, "dataset") != "") { return "hf-datasets" }
            return "huggingface"
        }
        if (__re_find(l, "github|^gh$") != "") { return "github" }
        if (__re_find(l, "wikipedia|^wiki") != "") { return "wikipedia" }
        return ""
    }

    string field(self, o, key) { return string(__get(o, key, "")) }
    any items(self, x) {
        if (typeof(x) == "array") { return x }
        return []
    }

    // search a site; returns a list of results (r.title, r.link, r.id, r.about)
    //   url.search("youtube", "lofi")   url.search("huggingface", "turkish bert")
    //   url.search("hf-datasets", "turkish")   url.search("github", "zig compiler")
    //   url.search("tr.wikipedia.org", "İstanbul")   url.search("soundcloud", "piano")
    any search(self, where, query, count = 5) {
        s = self.site(where)
        out = []
        if (s == "youtube" || s == "soundcloud") {
            y = self.ytdlp()
            if (y == "") { return out }
            pre = "ytsearch"
            if (s == "soundcloud") { pre = "scsearch" }
            j = __json_parse(__media_capture(y + " --flat-playlist -J --no-warnings " + self.q(pre + string(count) + ":" + query) + " 2>/dev/null"))
            for (e in __get(j, "entries", [])) {
                link = self.field(e, "url")
                if (s == "youtube") { link = "https://www.youtube.com/watch?v=" + self.field(e, "id") }
                about = self.field(e, "channel")
                if (about == "") { about = self.field(e, "uploader") }
                d = __get(e, "duration", 0)
                if (d != 0) { about = about + " (" + string(int(d) / 60) + ":" + substr(string(100 + int(d) % 60), 1, 3) + ")" }
                out.add(ZFound(s, self.field(e, "title"), link, self.field(e, "id"), about))
            }
            return out
        }
        if (s == "huggingface" || s == "hf-datasets") {
            api = "https://huggingface.co/api/models"
            page = "https://huggingface.co/"
            if (s == "hf-datasets") {
                api = "https://huggingface.co/api/datasets"
                page = "https://huggingface.co/datasets/"
            }
            for (m in self.items(__json_parse(self.hfget(api + "?search=" + self.encode(query) + "&sort=downloads&limit=" + string(count))))) {
                id = self.field(m, "id")
                out.add(ZFound(s, id, page + id, id, self.field(m, "pipeline_tag") + " downloads: " + self.field(m, "downloads")))
            }
            return out
        }
        if (s == "github") {
            j = self.json("https://api.github.com/search/repositories?q=" + self.encode(query) + "&per_page=" + string(count))
            for (r in __get(j, "items", [])) {
                out.add(ZFound(s, self.field(r, "full_name"), self.field(r, "html_url"), self.field(r, "full_name"), "stars: " + self.field(r, "stargazers_count") + " " + self.field(r, "description")))
            }
            return out
        }
        if (s == "wikipedia") {
            host = self.lang + ".wikipedia.org"
            if (__re_find(__lower(where), "^(https?://)?[a-z]+\\.wikipedia") != "") { host = __re_replace(__re_replace(__lower(where), "^https?://", ""), "/.*$", "") }
            j = self.json("https://" + host + "/w/api.php?action=opensearch&format=json&limit=" + string(count) + "&search=" + self.encode(query))
            if (typeof(j) != "array") { return out }
            if (len(j) < 4) { return out }
            i = 0
            while (i < len(j[1])) {
                out.add(ZFound(s, j[1][i], j[3][i], j[1][i], host))
                i += 1
            }
            return out
        }
        log("[url] search works on: youtube, soundcloud, huggingface, hf-datasets, github, wikipedia (not ", where, ")")
        return out
    }

    // print search results as a numbered list
    void show(self, results) {
        i = 0
        for (r in results) {
            log(" [", i, "] ", r.title, "  ", r.about)
            log("      ", r.link)
            i += 1
        }
        if (len(results) == 0) { log(" (no results)") }
    }

    // download one search result
    string download(self, item, target = "") {
        s = item.site
        if (s == "youtube" || s == "soundcloud") { return self.media(item.link, target) }
        if (s == "huggingface") { return self.hf(item.id, false, target) }
        if (s == "hf-datasets") { return self.hf(item.id, true, target) }
        if (s == "wikipedia") { return self.wikitext(item, target) }
        if (s == "github") {
            name = __re_replace(item.id, "^.*/", "")
            dir = target
            if (dir == "") { dir = name }
            if (__re_find(dir, "/$") != "") { dir = dir + name }
            r = self.repo("https://github.com/" + item.id + ".git", dir)
            if (!f.isdir(dir + "/.git")) { return "" }
            return dir
        }
        return self.request(item.link, target)
    }

    // search and download the first `count` results; returns their paths
    any grab(self, where, query, target = "", count = 1) {
        paths = []
        for (r in self.search(where, query, count)) {
            p = self.download(r, target)
            if (p != "") { paths.add(p) }
        }
        return paths
    }

    // yt-dlp does YouTube / SoundCloud (and ~1800 other video sites); installed on first use
    string ytdlp(self) {
        if (__media_capture("command -v yt-dlp") != "") { return "yt-dlp" }
        if (__media_run("python3 -m yt_dlp --version >/dev/null 2>&1") == 0) { return "python3 -m yt_dlp" }
        log("[url] installing yt-dlp (needed for YouTube / SoundCloud) ...")
        if (__media_capture("command -v brew") != "") {
            if (__media_run("brew install -q yt-dlp >/dev/null 2>&1") == 0) { return "yt-dlp" }
        }
        __media_run("python3 -m pip install -q --user -U yt-dlp >/dev/null 2>&1 || python3 -m pip install -q --user -U --break-system-packages yt-dlp >/dev/null 2>&1")
        if (__media_run("python3 -m yt_dlp --version >/dev/null 2>&1") == 0) { return "python3 -m yt_dlp" }
        log("[url] could not install yt-dlp; try: ", platform.hint("yt-dlp"))
        return ""
    }

    // download a video / song page. target: folder ("videolar/"), or a file name;
    // a name ending in .mp3 .m4a .wav .flac .opus keeps only the sound.
    // more: extra yt-dlp options. many = true downloads a whole playlist.
    // Returns the saved file (with many: the saved files, one per line).
    string media(self, link, target = "", more = "", many = false) {
        y = self.ytdlp()
        if (y == "") { return "" }
        dir = "."
        name = "%(title)s.%(ext)s"
        ext = ""
        if (target != "") {
            if (f.isdir(target) || __re_find(target, "/$") != "") { dir = __re_replace(target, "/+$", "") }
            else {
                p = __re_replace(target, "/[^/]*$", "")
                if (p != target) { dir = p }
                name = __re_replace(target, "^.*/", "")
                if (__re_find(name, "\\.[A-Za-z0-9]+$") != "") { ext = __lower(__re_replace(name, "^.*\\.", "")) }
                name = __re_replace(name, "\\.[A-Za-z0-9]+$", "") + ".%(ext)s"
            }
        }
        if (many) { name = "%(playlist_index)03d - " + name }
        f.mkdir(dir)
        extra = ""
        if (__re_find(ext, "^(mp3|m4a|wav|flac|opus)$") != "") { extra = " -x --audio-format " + ext }
        if (__re_find(ext, "^(mp4|mkv|webm)$") != "") { extra = " --merge-output-format " + ext }
        if (many) { extra = extra + " --yes-playlist" } else { extra = extra + " --no-playlist" }
        tmp = __zargv_env("TMPDIR", "/tmp") + "/zl-media-" + string(int(rand() * 1000000000))
        log("[url] downloading ", link, " ...")
        __media_run(y + " --no-warnings" + extra + more + " -P " + self.q(dir) + " -o " + self.q(name) + " --print-to-file after_move:filepath " + self.q(tmp) + " " + self.q(link))
        got = ""
        if (f.exists(tmp)) {
            for (line in __re_split(f.read(tmp), "\n")) {
                if (line != "" && f.exists(line)) {
                    if (got != "") { got = got + "\n" }
                    got = got + line
                }
            }
            f.delete(tmp)
        }
        if (got == "") {
            log("[url] download failed: ", link, "  (old yt-dlp? try: yt.update())")
            return ""
        }
        if (many) { log("[url] downloaded ", len(__re_split(got, "\n")), " files -> ", dir) }
        else { log("[url] downloaded -> ", got, " (", f.size(got), " bytes)") }
        return got
    }

    string hfauth(self) {
        t = __zargv_env("HF_TOKEN", "")
        if (t == "") { return "" }
        return " -H " + self.q("Authorization: Bearer " + t)
    }

    string hfget(self, link) { return __media_capture(self.curl() + self.hfauth() + " " + self.q(link)) }

    // download a whole Hugging Face model / dataset (only files matching url.only, if set)
    string hf(self, id, dataset = false, target = "") {
        base = "https://huggingface.co/"
        api = "https://huggingface.co/api/models/"
        if (dataset) {
            base = "https://huggingface.co/datasets/"
            api = "https://huggingface.co/api/datasets/"
        }
        files = __get(__json_parse(self.hfget(api + id)), "siblings", [])
        if (len(files) == 0) {
            log("[url] not found on Hugging Face: ", id, " (private? set HF_TOKEN)")
            return ""
        }
        name = __re_replace(id, "^.*/", "")
        dir = target
        if (dir == "") { dir = name }
        if (__re_find(dir, "/$") != "") { dir = dir + name }
        n = 0
        for (sib in files) {
            file = self.field(sib, "rfilename")
            if (self.only == "" || __re_find(file, self.only) != "") {
                dest = dir + "/" + file
                f.mkdir(__re_replace(dest, "/[^/]*$", ""))
                log("[url]   ", id, "/", file)
                if (__media_run(self.curl() + self.hfauth() + " -f -o " + self.q(dest) + " " + self.q(base + id + "/resolve/main/" + replace(file, " ", "%20"))) == 0) { n += 1 }
            }
        }
        log("[url] downloaded ", n, " files of ", id, " -> ", dir)
        return dir
    }

    // save a Wikipedia article as plain text (good training data for zai)
    string wikitext(self, item, target = "") {
        host = __re_replace(__re_replace(item.link, "^https?://", ""), "/.*$", "")
        j = self.json("https://" + host + "/w/api.php?action=query&format=json&formatversion=2&prop=extracts&explaintext=1&redirects=1&titles=" + self.encode(item.title))
        pages = __get(__get(j, "query", ""), "pages", [])
        if (len(pages) == 0) {
            log("[url] could not read ", item.link)
            return ""
        }
        name = __re_replace(item.title, "[/\\\\:]", "-") + ".txt"
        dest = target
        if (dest == "") { dest = name }
        if (f.isdir(dest) || __re_find(dest, "/$") != "") { dest = __re_replace(dest, "/+$", "") + "/" + name }
        parent = __re_replace(dest, "/[^/]*$", "")
        if (parent != dest && parent != "") { f.mkdir(parent) }
        f.write(dest, self.field(pages[0], "extract"))
        log("[url] saved ", item.title, " -> ", dest)
        return dest
    }

    // read a web page / API answer as text
    string get(self, link) { return __media_capture(self.curl() + " " + self.q(link)) }

    // read JSON and turn it into ZL values (lists, objects: x.key or x["key"])
    any json(self, link) { return __json_parse(self.get(link)) }

    // send data: text as it is, anything else as JSON
    string send(self, method, link, data = "") {
        if (typeof(data) == "string" && data == "") { return __media_capture(self.curl() + " -X " + method + " " + self.q(link)) }
        body = data
        kind = "text/plain"
        if (typeof(data) != "string") {
            body = __json_text(data)
            kind = "application/json"
        }
        tmp = __zargv_env("TMPDIR", "/tmp") + "/zl-url-" + string(int(rand() * 1000000000))
        f.write(tmp, body)
        out = __media_capture(self.curl() + " -X " + method + " -H " + self.q("Content-Type: " + kind) + " --data-binary @" + self.q(tmp) + " " + self.q(link))
        f.delete(tmp)
        return out
    }
    string post(self, link, data) { return self.send("POST", link, data) }
    string put(self, link, data) { return self.send("PUT", link, data) }
    string patch(self, link, data) { return self.send("PATCH", link, data) }
    string delete(self, link) { return self.send("DELETE", link) }

    // send a file like a web form does (field name "file" by default)
    string upload(self, link, path, name = "file") {
        if (!f.exists(path)) {
            log("[url] no such file: ", path)
            return ""
        }
        return __media_capture(self.curl() + " -F " + self.q(name + "=@" + path) + " " + self.q(link))
    }

    // HTTP status code of a link (200 = ok, 404 = not found, 0 = no answer)
    int status(self, link) {
        c = __re_replace(__media_capture(self.curl() + " -o /dev/null -w " + self.q("%" + "{http_code}") + " " + self.q(link) + " 2>/dev/null"), "[^0-9]", "")
        if (c == "") { return 0 }
        return int(c)
    }
    bool exists(self, link) {
        c = self.status(link)
        return c >= 200 && c < 400
    }

    // download many links into one folder; returns the saved paths
    any request_all(self, links, folder = "indirilenler/") {
        paths = []
        for (l in links) {
            p = self.request(l, folder)
            if (p != "") { paths.add(p) }
        }
        return paths
    }

    // open a link in the browser
    void open(self, link) { platform.open(link) }

    // ZL value -> JSON text, JSON text -> ZL value
    string to_json(self, value) { return __json_text(value) }
    any from_json(self, text) { return __json_parse(text) }

    // make text safe inside a web address
    string encode(self, text) {
        out = ""
        for (c in text) {
            if (__re_find(c, "^[A-Za-z0-9_.~-]$") != "") { out = out + c }
            else {
                for (b in bytes(c)) {
                    h = "0123456789ABCDEF"
                    out = out + "%" + h[b / 16] + h[b % 16]
                }
            }
        }
        return out
    }

    bool online(self) {
        return __media_run("curl -s -o /dev/null --max-time 5 https://www.google.com") == 0
    }
}

// short forms: repo(...) and request(...)
any repo(address, folder = "") { return url.repo(address, folder) }
any request(link, target = "", find = "") { return url.request(link, target, find) }
)ZLURL"},
  {"yt",R"ZLYT(#import { platform }
#import { url }
// =====================================================================
//  yt — YouTube: download videos and music, search, read video info
//
//    yt.download("https://www.youtube.com/watch?v=...")       // video
//    yt.download("lofi hip hop", "videolar/")                  // search, download the first hit
//    yt.audio("https://youtu.be/...", "muzik/")                // only the sound (mp3)
//    yt.playlist("https://www.youtube.com/playlist?list=...")  // whole playlist
//    yt.quality = 720                                          // best / 2160 / 1080 / 720 / 480 ...
//    r = yt.search("zl programming", 5)    yt.show(r)          r[0].download()
//    bilgi = yt.info(link)                 // title, channel, duration, views ...
//
//  Built on the url library (yt-dlp, installed on first use). Download only
//  videos you are allowed to (your own, or ones whose license allows it).
// =====================================================================

module yt {
    __construct__(self) {
        self.quality = "best"
        self.subtitles = ""
        self.folder = ""
    }

    // a link, a video id, or words to search for -> a link
    string link(self, what) {
        if (__re_find(what, "^https?://") != "") { return what }
        if (__re_find(what, "^[A-Za-z0-9_-]{11}$") != "" && __re_find(what, "[0-9_-]") != "") { return "https://www.youtube.com/watch?v=" + what }
        r = url.search("youtube", what, 1)
        if (len(r) == 0) {
            log("[yt] nothing found: ", what)
            return ""
        }
        log("[yt] found: ", r[0].title)
        return r[0].link
    }

    string options(self) {
        o = ""
        h = string(self.quality)
        if (h != "best" && h != "") {
            o = " -f " + url.q("bv*[height<=" + h + "]+ba/b[height<=" + h + "]")
        }
        if (self.subtitles != "") {
            o = o + " --write-subs --write-auto-subs --sub-langs " + url.q(self.subtitles)
        }
        return o
    }

    string where(self, target) {
        if (target == "") { return self.folder }
        return target
    }

    // download a video; returns the saved file ("" if it failed)
    string download(self, what, target = "") {
        l = self.link(what)
        if (l == "") { return "" }
        return url.media(l, self.where(target), self.options())
    }

    // download only the sound: kind = mp3 / m4a / wav / flac / opus
    string audio(self, what, target = "", kind = "mp3") {
        l = self.link(what)
        if (l == "") { return "" }
        return url.media(l, self.where(target), " -x --audio-format " + kind)
    }

    // download a whole playlist (or channel page); returns the list of files
    any playlist(self, link, target = "playlist/", only_audio = false) {
        more = self.options()
        if (only_audio) { more = " -x --audio-format mp3" }
        got = url.media(link, target, more, true)
        if (got == "") { return [] }
        return __re_split(got, "\n")
    }

    // search YouTube; results have .title .link .id .about and .download(folder)
    any search(self, query, count = 5) { return url.search("youtube", query, count) }
    void show(self, results) { url.show(results) }

    // video info as an object: .title .channel .duration .view_count .upload_date .description ...
    any info(self, what) {
        l = self.link(what)
        y = url.ytdlp()
        if (l == "" || y == "") { return None }
        j = __json_parse(__media_capture(y + " -J --no-playlist --no-warnings " + url.q(l) + " 2>/dev/null"))
        if (typeof(j) != "object" && typeof(j) != "dict") {
            log("[yt] could not read ", l)
            return None
        }
        d = int(__get(j, "duration", 0))
        log("[yt] ", __get(j, "title", ""), "  |  ", __get(j, "channel", ""), "  |  ", d / 60, ":", substr(string(100 + d % 60), 1, 3), "  |  views: ", __get(j, "view_count", "?"))
        return j
    }

    // YouTube changes often; when downloads start failing, update yt-dlp
    void update(self) {
        y = url.ytdlp()
        if (y == "yt-dlp" && platform.mac && platform.has("brew")) { __media_run("brew upgrade yt-dlp") }
        else { __media_run("python3 -m pip install -q --user -U yt-dlp || python3 -m pip install -q --user -U --break-system-packages yt-dlp") }
        log("[yt] yt-dlp: ", __re_replace(__media_capture(y + " --version"), "\\s+$", ""))
    }
}
)ZLYT"},
  {"disk",R"ZLDISK(#import { platform }
// =====================================================================
//  disk — hard disks, volumes and folders
//
//    disk.drive("USB")                  // work on this disk from now on (name, mount,
//                                       //   device, "C:" on Windows/WSL); disk.drive() = current
//    disk.show()                        // table of every mounted disk
//    for (v in disk.list()) { log(v.mount, " ", disk.human(v.free)) }
//    v = disk.info(".")                 // the disk this folder is on
//    disk.free()  disk.total()  disk.used()        // bytes (chosen disk, or disk.free("/"))
//    disk.human(123456789)              // "117.7 MB"
//    disk.usage("examples")             // size of a folder (bytes)
//    disk.biggest("~/Downloads", 10)    // the 10 largest files
//    disk.find("~/Desktop", "*.zl")     // search by name (recursive)
//    disk.walk("examples")              // every file below a folder
//    disk.modified("a.txt")             // last change (unix seconds)
//    disk.drives()                      // physical disks (diskutil / lsblk)
//    disk.sector("/dev/disk0", 0)       // raw bytes of one sector (read only, needs sudo)
//
//    disk.create_mainfolder("Projeler")    // a main folder like Desktop / Downloads
//    disk.createfolder("fotolar", "Projeler")  // a folder inside a folder
//    disk.create("Projeler/notlar.txt", "merhaba")   // a new file (with text)
//    disk.read("Projeler/notlar.txt")      // text of a file, or the names in a folder
//
//  Works on macOS, Linux and Windows (WSL): df, du, find; diskutil on Mac, lsblk on Linux;
//  on WSL the Windows drives (C:, D:...) and Windows folders (Desktop, Downloads...) are used.
// =====================================================================

module DiskVolume {
    __construct__(self, device, mount, total, used, free, percent) {
        self.device = device
        self.mount = mount
        self.total = total
        self.used = used
        self.free = free
        self.percent = percent
        self.name = __re_replace(mount, "^.*/", "")
        if (self.name == "") { self.name = mount }
    }

    string show(self) {
        return self.mount + "  " + disk.human(self.used) + " / " + disk.human(self.total) + " (" + string(self.percent) + "%), free " + disk.human(self.free) + "  [" + self.device + "]"
    }
}

module disk {
    __construct__(self) {
        self.current = ""
    }

    string q(self, s) { return "'" + replace(s, "'", "'\\''") + "'" }

    // "~/x" -> "/Users/you/x"
    // "" -> the selected drive (or "."), relative paths -> inside the selected drive
    string path(self, p) {
        if (p == "~") { return self.home() }
        if (__re_test(p, "^~/")) { return self.home() + substr(p, 1, len(p)) }
        if (self.current == "") {
            if (p == "") { return "." }
            return p
        }
        if (p == "" || p == ".") { return self.current }
        if (__re_test(p, "^/")) { return p }
        if (__re_test(self.current, "/$")) { return self.current + p }
        return self.current + "/" + p
    }

    // choose the disk the library works on:
    //   disk.drive("USB")  disk.drive("/Volumes/USB")  disk.drive("disk4s1")  disk.drive("/dev/sdb1")
    //   disk.drive("C:")   (Windows / WSL)    disk.drive("/")  (main disk)
    //   disk.drive("")  back to normal (current folder)      disk.drive()  the chosen disk
    any drive(self, which = None) {
        if (which == None) {
            if (self.current == "") { return self.info(".") }
            return self.info(self.current)
        }
        w = ""
        if (typeof(which) == "DiskVolume") { w = which.mount }
        else { w = string(which) }
        if (w == "") {
            self.current = ""
            return None
        }
        // Windows drive letter under WSL: "C:" / "c" -> /mnt/c
        if (__re_test(w, "^[A-Za-z]:?[\\/]?$")) {
            m = "/mnt/" + substr(w, 0, 1).lower()
            if (f.isdir(m)) {
                self.current = m
                return self.info(m)
            }
        }
        dev = __re_replace(w, "^/dev/", "")
        for (v in self.list(true)) {
            vd = __re_replace(v.device, "^/dev/", "")
            if (v.mount == w || vd == dev || v.name.lower() == w.lower()) {
                self.current = v.mount
                return v
            }
        }
        // a folder: use the disk it is on
        if (f.isdir(self.path(w))) {
            v = self.info(w)
            if (v != None) {
                self.current = v.mount
                return v
            }
        }
        log("[disk] no disk called '", w, "'. Disks:")
        self.show()
        return None
    }

    string home(self) { return __media_capture("printf %s \"$HOME\"") }
    string desktop(self) { return self.home() + "/Desktop" }
    string downloads(self) { return self.home() + "/Downloads" }
    string root(self) { return "/" }
    string system(self) { return __re_replace(__media_capture("uname -s"), "\\s+$", "") }

    string trim(self, s) { return __re_replace(s, "^\\s+|\\s+$", "") }

    // parse `df -kP` output into DiskVolume objects
    array parse(self, out, everything) {
        result = []
        first = true
        for (line in __re_split(out, "\n")) {
            if (first) {
                first = false
                continue
            }
            g = __re_groups(line, "^(.+?)\\s+(\\d+)\\s+(\\d+)\\s+(\\d+)\\s+(\\d+)%\\s+(.*)$")
            if (len(g) < 6) { continue }
            total = int(g[1]) * 1024
            m = g[5]
            if (!everything) {
                if (total == 0) { continue }
                if (__re_test(g[0], "^(devfs|tmpfs|devtmpfs|overlay|shm|udev|none|map )")) { continue }
                if (__re_test(m, "^/System/Volumes/") && m != "/System/Volumes/Data") { continue }
                if (__re_test(m, "^/(dev|run|proc|sys|snap)(/|$)|^/private/var/vm|^/mnt/wsl|^/usr/lib/wsl|^/init$|^/mnt/wslg")) { continue }
            }
            result.add(DiskVolume(g[0], m, total, int(g[2]) * 1024, int(g[3]) * 1024, int(g[4])))
        }
        return result
    }

    // every mounted disk; disk.list(true) also shows system / virtual ones
    array list(self, everything = false) {
        return self.parse(__media_capture("df -kP 2>/dev/null"), everything)
    }

    // the disk a file or folder is on
    any info(self, where = "") {
        r = self.parse(__media_capture("df -kP " + self.q(self.path(where)) + " 2>/dev/null"), true)
        if (len(r) == 0) {
            log("[disk] not found: ", where)
            return None
        }
        return r[0]
    }

    int total(self, where = "") { return self.info(where).total }
    int used(self, where = "") { return self.info(where).used }
    int free(self, where = "") { return self.info(where).free }
    int percent(self, where = "") { return self.info(where).percent }

    // 1536 -> "1.5 KB"
    string human(self, n) {
        units = ["B", "KB", "MB", "GB", "TB", "PB"]
        v = float(n)
        i = 0
        while (v >= 1024.0 && i < 5) {
            v = v / 1024.0
            i++
        }
        if (i == 0) { return string(int(n)) + " B" }
        return string(floor(v * 10.0 + 0.5) / 10.0) + " " + units[i]
    }

    // print a table of the disks
    void show(self, everything = false) {
        for (v in self.list(everything)) { log(v.show()) }
    }

    // size of a folder (or file) in bytes, counting everything inside
    int usage(self, where = "") {
        g = __re_groups(__media_capture("du -sk " + self.q(self.path(where)) + " 2>/dev/null"), "^(\\d+)")
        if (len(g) == 0) { return 0 }
        return int(g[0]) * 1024
    }

    // every file below a folder (full paths)
    array walk(self, where = "") {
        result = []
        for (line in __re_split(__media_capture("find " + self.q(self.path(where)) + " -type f 2>/dev/null"), "\n")) {
            if (line != "") { result.add(line) }
        }
        return result
    }

    // search by name below a folder: "*.zl", "rapor*", "notes.txt" (case ignored)
    array find(self, where, pattern) {
        result = []
        for (line in __re_split(__media_capture("find " + self.q(self.path(where)) + " -iname " + self.q(pattern) + " 2>/dev/null"), "\n")) {
            if (line != "") { result.add(line) }
        }
        return result
    }

    // the n largest files below a folder: list of [bytes, path]
    array biggest(self, where = "", n = 10) {
        result = []
        c = "find " + self.q(self.path(where)) + " -type f -exec du -k {} + 2>/dev/null | sort -rn | head -n " + string(int(n))
        for (line in __re_split(__media_capture(c), "\n")) {
            g = __re_groups(line, "^(\\d+)\\s+(.*)$")
            if (len(g) == 2) { result.add([int(g[0]) * 1024, g[1]]) }
        }
        return result
    }

    // last change time of a file or folder (unix seconds, 0 if missing)
    int modified(self, where) {
        g = __re_groups(__media_capture("date -r " + self.q(self.path(where)) + " +%s 2>/dev/null"), "^(\\d+)")
        if (len(g) == 0) { return 0 }
        return int(g[0])
    }

    // "mac", "linux" or "wsl" (Windows)
    string os(self) { return platform.name }

    // physical disks and partitions, as text (Windows drives on WSL)
    string drives(self) {
        if (platform.mac) { return __media_capture("diskutil list 2>&1") }
        if (platform.wsl) {
            w = platform.powershell("Get-Volume | Where-Object DriveLetter | Sort-Object DriveLetter | Format-Table -AutoSize DriveLetter,FileSystemLabel,FileSystem,DriveType,@{n='Size(GB)';e={[math]::Round($_.Size/1GB,1)}},@{n='Free(GB)';e={[math]::Round($_.SizeRemaining/1GB,1)}}")
            return "Windows drives:\n" + w + "\nWSL (Linux) disks:\n" + __media_capture("lsblk -o NAME,SIZE,TYPE,FSTYPE,MOUNTPOINT 2>&1")
        }
        return __media_capture("lsblk -o NAME,SIZE,TYPE,FSTYPE,MOUNTPOINT,MODEL 2>&1")
    }

    // details of one disk (diskutil info / lsblk / Windows Get-Volume), as text
    string details(self, device) {
        if (platform.mac) { return __media_capture("diskutil info " + self.q(device) + " 2>&1") }
        if (platform.wsl && __re_test(device, "^[A-Za-z]:?$")) { return platform.powershell("Get-Volume -DriveLetter " + substr(device, 0, 1) + " | Format-List") }
        return __media_capture("lsblk -O " + self.q(device) + " 2>&1")
    }

    // raw bytes of one sector (READ ONLY). Needs root: run the program with sudo.
    //   disk.sector("/dev/disk0", 0)   (Mac: /dev/rdiskN is faster)   Linux: "/dev/sda"
    array sector(self, device, number = 0, size = 512) {
        result = []
        c = "dd if=" + self.q(device) + " bs=" + string(int(size)) + " skip=" + string(int(number)) + " count=1 2>/dev/null | od -An -v -tu1"
        for (x in __re_split(self.trim(__media_capture(c)), "\\s+")) {
            if (x != "") { result.add(int(x)) }
        }
        if (len(result) == 0) { log("[disk] could not read ", device, " (needs sudo, and the right device name)") }
        return result
    }

    // ---- making and reading things ----

    // mkdir -p without stopping the program when it is not allowed
    bool mkdir(self, p) { return __media_run("mkdir -p " + self.q(p) + " 2>/dev/null") == 0 }

    // where main folders live: the root of the chosen disk, otherwise your home folder
    // (where Desktop, Downloads, Documents ... are)
    string mainbase(self) {
        if (self.current != "") { return self.current }
        if (platform.wsl && platform.winhome() != "") { return platform.winhome() }
        return self.home()
    }

    // a main folder, like Desktop or Downloads; returns its full path
    //   disk.create_mainfolder("Projeler")   ->  /Users/you/Projeler   (or /Volumes/USB/Projeler after disk.drive("USB"))
    string create_mainfolder(self, name) {
        base = self.mainbase()
        p = base + "/" + name
        if (__re_test(base, "/$")) { p = base + name }
        if (f.isdir(p)) { return p }
        self.mkdir(p)
        if (!f.isdir(p)) {
            log("[disk] could not create ", p, " (no permission? try a folder in your home)")
            return ""
        }
        return p
    }

    // the main folders: Desktop, Downloads, ... and the ones you made
    array mainfolders(self) {
        result = []
        for (p in f.folders(self.mainbase())) {
            if (!__re_test(p, "/\\.[^/]*$") && !__re_test(p, "/(Library|snap)$")) { result.add(p) }
        }
        return result
    }

    // full path of a main folder by name: "Desktop" / "Masaüstü", "Downloads" / "İndirilenler", ...
    string mainfolder(self, name) {
        n = string(name).lower()
        h = self.mainbase()
        if (self.current != "") { h = self.home() }
        // Windows (WSL): its own folders, also when OneDrive moved them
        if (platform.wsl) {
            if (n == "desktop" || n == "masaüstü" || n == "masaustu") { return platform.winfolder("Desktop") }
            if (n == "documents" || n == "belgeler") { return platform.winfolder("MyDocuments") }
            if (n == "pictures" || n == "resimler") { return platform.winfolder("MyPictures") }
            if (n == "music" || n == "müzik" || n == "muzik") { return platform.winfolder("MyMusic") }
            if (n == "movies" || n == "videos" || n == "videolar" || n == "filmler") { return platform.winfolder("MyVideos") }
        }
        if (n == "desktop" || n == "masaüstü" || n == "masaustu") { return h + "/Desktop" }
        if (n == "downloads" || n == "indirilenler" || n == "i̇ndirilenler") { return h + "/Downloads" }
        if (n == "documents" || n == "belgeler") { return h + "/Documents" }
        if (n == "pictures" || n == "resimler") { return h + "/Pictures" }
        if (n == "music" || n == "müzik" || n == "muzik") { return h + "/Music" }
        if (n == "movies" || n == "videos" || n == "videolar" || n == "filmler") {
            if (f.isdir(h + "/Movies")) { return h + "/Movies" }
            return h + "/Videos"
        }
        if (n == "home" || n == "ev") { return h }
        p = self.mainbase() + "/" + name
        if (f.isdir(p)) { return p }
        log("[disk] no main folder called '", name, "'")
        return ""
    }

    // a folder inside a folder (made with its parents); returns its full path
    //   disk.createfolder("fotolar")              in the chosen disk / current folder
    //   disk.createfolder("2025", "~/Desktop/fotolar")
    string createfolder(self, name, where = "") {
        base = self.path(where)
        p = base + "/" + name
        if (__re_test(base, "/$")) { p = base + name }
        self.mkdir(p)
        if (!f.isdir(p)) {
            log("[disk] could not create ", p)
            return ""
        }
        return p
    }

    // a new file (its folders are made too); returns its full path
    //   disk.create("notlar.txt")   disk.create("~/Desktop/a.txt", "first line")
    string create(self, name, text = "") {
        p = self.path(name)
        if (f.exists(p)) {
            log("[disk] already exists: ", p)
            return p
        }
        dir = __re_replace(p, "/[^/]*$", "")
        if (dir != p && dir != "" && !f.isdir(dir)) { self.mkdir(dir) }
        if (__media_run("touch " + self.q(p) + " 2>/dev/null") != 0) {
            log("[disk] could not create ", p, " (no permission?)")
            return ""
        }
        f.write(p, string(text))
        return p
    }

    // a file -> its text;  a folder -> the names inside it
    any read(self, where) {
        p = self.path(where)
        if (f.isdir(p)) { return f.list(p) }
        if (f.exists(p)) { return f.read(p) }
        log("[disk] not found: ", p)
        return ""
    }

    // open a folder in Finder / the file manager
    void open(self, where = "") { platform.open(self.path(where)) }
}
)ZLDISK"},
  {"platform",R"ZLPLATFORM(// =====================================================================
//  platform — which computer this is, and the right way to do common
//  things on each one: macOS, Linux, Windows (through WSL)
//
//    platform.name                      "mac" | "linux" | "wsl"
//    platform.mac  platform.linux  platform.wsl  platform.windows   (true / false)
//      (linux is true on WSL too: WSL is Linux running inside Windows)
//    platform.open("~/Desktop")         Finder / file manager / Windows Explorer
//    platform.open("https://...")       the web browser
//    platform.sound("a.wav")            play a sound file (in the background)
//    platform.beep("move")              short system sound: move, capture, check, end, error
//    platform.has("ffmpeg")             is this command installed?
//    platform.install("yt-dlp")         install with Homebrew / pip / apt (asks when needed)
//    platform.hint("mpv")               how to install it on this computer, as text
//    platform.winhome()                 WSL: the Windows user folder (/mnt/c/Users/you)
//    platform.winfolder("Desktop")      WSL: a Windows folder (Desktop, Documents, ...)
//    platform.winpath(p)  platform.linuxpath(p)    WSL: convert paths
// =====================================================================

module platform {
    __construct__(self) {
        u = __re_replace(__media_capture("uname -s 2>/dev/null"), "\\s+$", "")
        self.mac = u == "Darwin"
        self.linux = !self.mac
        self.wsl = false
        if (self.linux) {
            v = __media_capture("cat /proc/version 2>/dev/null").lower()
            if (__re_test(v, "microsoft|wsl") || __zargv_env("WSL_DISTRO_NAME", "") != "") { self.wsl = true }
        }
        self.windows = self.wsl
        self.name = "linux"
        if (self.mac) { self.name = "mac" }
        if (self.wsl) { self.name = "wsl" }
        self.home_win = ""
    }

    string q(self, s) { return "'" + replace(string(s), "'", "'\\''") + "'" }
    string trim(self, s) { return __re_replace(s, "^\\s+|\\s+$", "") }

    bool has(self, cmd) { return __media_capture("command -v " + self.q(cmd) + " 2>/dev/null") != "" }

    // ---- WSL: Windows paths and folders ----
    string winpath(self, p) {
        if (!self.wsl) { return p }
        return self.trim(__media_capture("wslpath -w " + self.q(p) + " 2>/dev/null"))
    }
    string linuxpath(self, p) {
        if (!self.wsl) { return p }
        return self.trim(__media_capture("wslpath -u " + self.q(p) + " 2>/dev/null"))
    }
    string powershell(self, code) {
        if (!self.wsl) { return "" }
        return replace(__media_capture("powershell.exe -NoProfile -NonInteractive -Command " + self.q(code) + " 2>/dev/null"), "\r", "")
    }
    string winhome(self) {
        if (!self.wsl) { return __media_capture("printf %s \"$HOME\"") }
        if (self.home_win == "") {
            w = self.trim(replace(__media_capture("cd /mnt/c 2>/dev/null && cmd.exe /c 'echo %USERPROFILE%' 2>/dev/null"), "\r", ""))
            if (w != "" && !__re_test(w, "%")) { self.home_win = self.linuxpath(w) }
        }
        return self.home_win
    }
    // Desktop, Documents, Pictures, Music, Videos (follows OneDrive if Windows moved them there)
    string winfolder(self, name) {
        if (!self.wsl) { return "" }
        w = self.trim(self.powershell("[Environment]::GetFolderPath('" + name + "')"))
        if (w != "") { return self.linuxpath(w) }
        return self.winhome() + "/" + name
    }

    // ---- open a file, folder or web address with the system ----
    void open(self, target) {
        t = string(target)
        if (__re_test(t, "^~/")) { t = __media_capture("printf %s \"$HOME\"") + substr(t, 1, len(t)) }
        bool link = __re_test(t, "^[a-z]+://")
        if (self.mac) {
            __media_run("open " + self.q(t) + " >/dev/null 2>&1")
        } elif (self.wsl) {
            if (link) { __media_run("cd /mnt/c && cmd.exe /c start '' " + self.q(t) + " >/dev/null 2>&1") }
            else { __media_run("explorer.exe " + self.q(self.winpath(t)) + " >/dev/null 2>&1") }
        } else {
            __media_run("xdg-open " + self.q(t) + " >/dev/null 2>&1 &")
        }
    }

    // ---- sound ----
    void sound(self, path) {
        if (!f.exists(path)) { return }
        if (self.mac) { __media_run("afplay " + self.q(path) + " >/dev/null 2>&1 &") }
        elif (self.has("paplay") && (!self.wsl || __zargv_env("PULSE_SERVER", "") != "")) { __media_run("paplay " + self.q(path) + " >/dev/null 2>&1 &") }
        elif (self.wsl && __re_test(path.lower(), "\\.wav$")) {
            __media_run("powershell.exe -NoProfile -c " + self.q("(New-Object Media.SoundPlayer '" + self.winpath(path) + "').PlaySync()") + " >/dev/null 2>&1 &")
        }
        elif (self.has("aplay") && __re_test(path.lower(), "\\.wav$")) { __media_run("aplay -q " + self.q(path) + " >/dev/null 2>&1 &") }
        elif (self.has("ffplay")) { __media_run("ffplay -nodisp -autoexit -v quiet " + self.q(path) + " >/dev/null 2>&1 &") }
    }

    // move, capture, check, end, error
    void beep(self, kind = "move") {
        if (self.mac) {
            n = "Pop"
            if (kind == "capture") { n = "Tink" }
            if (kind == "check") { n = "Ping" }
            if (kind == "end") { n = "Glass" }
            if (kind == "error") { n = "Basso" }
            self.sound("/System/Library/Sounds/" + n + ".aiff")
        } elif (self.wsl) {
            n = "Windows Navigation Start"
            if (kind == "capture") { n = "Windows Ding" }
            if (kind == "check") { n = "Windows Exclamation" }
            if (kind == "end") { n = "tada" }
            if (kind == "error") { n = "Windows Critical Stop" }
            self.sound("/mnt/c/Windows/Media/" + n + ".wav")
        } else {
            n = "message"
            if (kind == "capture") { n = "bell" }
            if (kind == "check") { n = "dialog-warning" }
            if (kind == "end") { n = "complete" }
            if (kind == "error") { n = "dialog-error" }
            self.sound("/usr/share/sounds/freedesktop/stereo/" + n + ".oga")
        }
    }

    // ---- installing tools ----
    // brew / apt names can differ: platform.install("yt-dlp", "yt-dlp", "yt-dlp")
    string hint(self, brew, apt = "") {
        a = apt
        if (a == "") { a = brew }
        if (self.mac) { return "brew install " + brew }
        return "sudo apt install " + a
    }
    bool install(self, brew, apt = "", pip = "") {
        a = apt
        if (a == "") { a = brew }
        if (self.mac) {
            if (!self.has("brew")) {
                log("[platform] Homebrew is needed: https://brew.sh")
                return false
            }
            return __media_run("brew install -q " + self.q(brew) + " >/dev/null 2>&1") == 0
        }
        if (pip != "" && self.has("python3")) {
            if (__media_run("python3 -m pip install -q --user --break-system-packages " + self.q(pip) + " >/dev/null 2>&1") == 0) { return true }
            if (__media_run("python3 -m pip install -q --user " + self.q(pip) + " >/dev/null 2>&1") == 0) { return true }
        }
        if (self.has("apt-get")) {
            log("[platform] installing ", a, " (sudo may ask for your password)")
            return __media_run("sudo apt-get install -y -q " + self.q(a)) == 0
        }
        if (self.has("dnf")) { return __media_run("sudo dnf install -y " + self.q(a)) == 0 }
        if (self.has("pacman")) { return __media_run("sudo pacman -S --noconfirm " + self.q(a)) == 0 }
        log("[platform] please install ", a)
        return false
    }
}
)ZLPLATFORM"},
  {"re",R"ZLRE(
// ---- internal library: re (regex) ----
// Fast native engine (C++ std::regex, ECMAScript syntax) lives in the runtime.

module ReToken {
    __construct__(self, kind, value, pos = 0) {
        self.type = kind
        self.value = value
        self.pos = pos
    }
    string show(self) {
        return "{" + self.type + ", " + self.value + "}"
    }
}

module re {
    bool test(self, text, pattern) { return __re_test(text, pattern) }
    int match(self, target, pattern) { return __re_match(target, pattern) }
    array match_all(self, target, pattern) { return __re_match_all(target, pattern) }
    string find(self, text, pattern) { return __re_find(text, pattern) }
    array find_all(self, text, pattern) { return __re_find_all(text, pattern) }
    array groups(self, text, pattern) { return __re_groups(text, pattern) }
    string replace(self, text, pattern, new_text) { return __re_replace(text, pattern, new_text) }
    array split(self, text, pattern) { return __re_split(text, pattern) }
    array tokenize(self, text, rules) { return __re_tokenize(text, rules) }
}
)ZLRE"}
 };
 return libs;
}
