# Executable Security & Config Audit Runbook

A zero-dependency executable Markdown runbook demonstrating `shimu`'s pure-core crypto, JWT verification, CSV + deep-merge config analysis, custom sorting, and Markdown report generation.

Run without side effects or network access (`--allow core` / `--deny exec,http,fs-write`):

```sh
./shimu --check --md examples/demos/security_audit.md
./shimu --allow core --md examples/demos/security_audit.md
```

## 1. Verify an HS256 JWT (Pure Core - `jwt/decode` + `hash/hmac-sha256` + `b64/url-encode`)

`jwt/decode` decodes and validates token structure; pairing it with `hash/hmac-sha256` and `b64/url-encode` provides end-to-end cryptographic HS256 verification even under `env -i PATH=""`.

```shimu
(defn jwt-verify-hs256 (token secret)
  (let ((dec (jwt/decode token))
        (parts (str/split token "."))
        (signing-input (str (nth parts 0) "." (nth parts 1))))
    (let ((expected-sig (b64/url-encode-bytes (hex/decode-bytes (hash/hmac-sha256 secret signing-input)))))
      (map "valid" (str/const-eq? expected-sig (get dec "signature"))
           "alg" (get (get dec "header") "alg")
           "sub" (get (get dec "payload") "sub")
           "role" (get (get dec "payload") "role")))))

(def demo-secret "super-secret-signing-key")
(def demo-hdr (b64/url-encode (json/encode (map "alg" "HS256" "typ" "JWT"))))
(def demo-pay (b64/url-encode (json/encode (map "sub" "svc-deploy" "role" "auditor"))))
(def demo-sig (b64/url-encode-bytes (hex/decode-bytes (hash/hmac-sha256 demo-secret (str demo-hdr "." demo-pay)))))
(def demo-jwt (str demo-hdr "." demo-pay "." demo-sig))

(def jwt-ok (jwt-verify-hs256 demo-jwt demo-secret))
(def jwt-tampered (jwt-verify-hs256 (str demo-hdr "." demo-pay ".bad_sig") demo-secret))
(assert (get jwt-ok "valid") "valid JWT must verify")
(assert (not (get jwt-tampered "valid")) "tampered JWT must fail")
```

## 2. Merge Layered Policy Configs (`map/deep-merge`) & Audit Service Inventory (`csv/parse` + `zip-map` + `list/sort-with`)

```shimu
(def base-policy
  (map "tls" (map "min_version" "1.2" "hsts" true)
       "limits" (map "timeout_ms" 5000 "retries" 3)))

(def prod-override
  (map "tls" (map "min_version" "1.3")
       "limits" (map "retries" 1)))

(def effective-policy (map/deep-merge base-policy prod-override))

(def inventory-csv
  (str "service,owner,risk,port\n"
       "auth-api,sec|ops,90,443\n"
       "docs-web,devrel,15,8080\n"
       "billing,finops,85,8443\n"))

(def parsed-csv (csv/parse inventory-csv))
(def hdrs (first parsed-csv))
(def services (list/map (fn (r) (zip-map hdrs r)) (rest parsed-csv)))

; Sort services descending by numeric risk score
(def ranked
  (list/sort-with (fn (a b) (- (to-int (get b "risk")) (to-int (get a "risk"))))
                  services))
```

## 3. Render Safe Markdown Audit Report (`table/format` + `hash/sha1` + `str/shell-quote` + `str/html-escape`)

```shimu
(def table-rows
  (list/map (fn (s)
              (list (get s "service")
                    (get s "owner")
                    (get s "risk")
                    (str/slice (hash/sha1 (get s "service")) 0 8)))
            ranked))

(def md-report (table/format (list "Service" "Owner" "Risk" "SHA1-8") table-rows))
(println md-report)

(map "jwt_verified" (get jwt-ok "valid")
     "jwt_tampered_rejected" (not (get jwt-tampered "valid"))
     "tls_min" (get-in effective-policy (list "tls" "min_version"))
     "hsts" (get-in effective-policy (list "tls" "hsts"))
     "top_risk_service" (get (first ranked) "service")
     "safe_cmd" (str "audit " (str/shell-quote "prod 'us-east'"))
     "safe_html" (str/html-escape "<tag & \"ok\">"))
```
