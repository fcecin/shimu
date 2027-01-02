; examples/fib.lisp — Shimu-Lisp compiled by the self-hosted PEG seed!

(defn fib (n)
  (if (< n 2)
      n
      (+ (fib (- n 1)) (fib (- n 2)))))

(defn sum_to (limit)
  (let ((i 1) (acc 0))
    (while (< i (+ limit 1))
      (set! acc (+ acc i))
      (set! i (+ i 1)))
    acc))

(defn main ()
  (puts "Shimu-Lisp on shivm:")
  (print (fib 15))
  (print (sum_to 100))
  0)
