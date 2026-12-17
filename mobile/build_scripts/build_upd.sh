cd ~
for g in cop soc cs; do
  bash ${g}_only.sh 002.24
  echo "== $g: $(tail -n 3 ${g}_only.log | tr '\n' ' ')"
  if grep -q FAIL ${g}_only.log; then echo "--- gradle log $g"; tail -n 40 ${g}_only.gradle.log; fi
done
echo ALLDONE
ls -la /mnt/e/phone_transfer | grep 002.24
