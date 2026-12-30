program NetSana2Demo;
{ Demonstrates IPv4 parse/format, loopback UDP round-trip, SANA-II device query,
  Internet URL parsing, HTTP GET builder, and DNS localhost resolution. }
uses Network, Sana2, Internet;

var
  IP, DnsIP: Cardinal;
  IPStr, MacStr, Scheme, Host, Path, HttpReq: ShortString;
  Port, LoopBytes, OKUrl: LongInt;
  S2: TSana2Info;
begin
  IP := NetParseIPv4('10.0.2.15');
  NetFormatIPv4(IP, IPStr);
  LoopBytes := NetLoopbackTest(19876);

  Sana2QueryDevice(@S2);
  Sana2GetMACStr(MacStr);

  OKUrl := InetParseURL('https://www.aminet.net:443/recent', Scheme, Host, Port, Path);
  InetBuildHTTPGet(Host, Path, HttpReq);
  DnsIP := InetDNSResolve('localhost');

  WriteLn('NET_SANA2_OK ip=', IPStr, ' loop=', LoopBytes,
          ' mtu=', S2.MTU, ' mac=', MacStr,
          ' url=', OKUrl, ' host=', Host, ' port=', Port,
          ' dns=', DnsIP);
end.
