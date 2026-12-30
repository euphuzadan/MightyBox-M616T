far=http://$PUBLIC:8098
near=http://$SERVER:8098
for setting in all eth0; do echo 0 > /proc/sys/net/ipv6/conf/$setting/disable_ipv6; done
echo 0 > /proc/sys/net/ipv6/conf/eth0/accept_dad
echo 0 > /proc/sys/net/ipv4/tcp_fastopen
ip route add $PUBLIC/32 dev eth0
ip -6 addr add $OWN6/64 dev eth0
ip -6 route add $PUBLIC6/128 dev eth0
ip -6 route add $HOME6/128 dev eth0
cp $network/etc/resolv.conf $out/resolv.conf
echo "nameserver $SERVER" > $network/etc/resolv.conf
all_frames=900
public() { address "$@" --public-only 1; }
hits() { wget -q -O - $near/hits; }
checks() { public probe --address "$far/$1"; }
plays() { has "$1" '"kind":"video","plays":true' "$(checks "$2")"; }
refuses() { has "$1" '"plays":false,"refusal":"'"$3"'"' "$(checks "$2")"; }
plays_whole() {
  piped public play --address "$far/$2"
  expect "$1 ends well" 0 $?
  expect "$1 shows each picture" $all_frames "$(frames)"
}
asked() { echo "$seen" | tr ' ' '\n' | grep -c "$1"; }
number=0
until hits > /dev/null 2>&1 || [ $number -ge 30 ]; do number=$((number + 1)); sleep 1; done
