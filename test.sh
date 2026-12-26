# Sends one slow request, then a big file, then a small file
curl -s -o /dev/null http://127.0.0.1:8080/slow &
sleep 1
curl -s -o /dev/null http://127.0.0.1:8080/big.html &
sleep 1
curl -s -o /dev/null http://127.0.0.1:8080/small.html &
wait
echo "Test finished"