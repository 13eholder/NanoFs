## Ext4
* `mdtest -z 10 -b 2 -I 100 -i 3`:
```
1 tasks, 204700 files/directories

SUMMARY rate: (of 3 iterations)
   Operation                      Max            Min           Mean        Std Dev
   ---------                      ---            ---           ----        -------
   Directory creation        :      71789.736      70639.685      71147.441        479.047
   Directory stat            :     388381.946     383156.055     385296.711       2235.569
   Directory removal         :     105773.762     104075.887     104761.085        730.811
   File creation             :     114410.166      97493.514     108665.918       7901.136
   File stat                 :     378840.790     377919.562     378383.314        376.116
   File read                 :     307862.898     306961.426     307396.546        368.686
   File removal              :     174381.539     171260.775     173175.028       1368.811
   Tree creation             :      88301.843      75935.699      83792.391       5575.744
   Tree removal              :      10046.248       9934.370      10005.408         50.419
```
---
* `mpirun -np 4 mdtest -z 10 -b 2 -I 100 -i 3` 启用四进程:
```
4 tasks, 818800 files/directories
SUMMARY rate: (of 3 iterations)
   Operation                      Max            Min           Mean        Std Dev
   ---------                      ---            ---           ----        -------
   Directory creation        :      74062.213      70345.652      71796.283       1623.108
   Directory stat            :    1491801.806    1480917.640    1485658.090       4544.765
   Directory removal         :     112382.287     102623.458     106341.011       4309.552
   File creation             :     242165.863     215091.459     226987.507      11293.894
   File stat                 :    1475404.541    1426888.974    1458686.005      22492.813
   File read                 :    1017926.341    1013176.528    1014894.067       2149.979
   File removal              :     180036.683     174075.181     176589.161       2521.568
   Tree creation             :      85251.247      72899.024      77938.370       5292.829
   Tree removal              :       2353.255       2286.396       2326.378         28.825
```

## Fuse-PassThrough
    使用libfuse高阶api,用户只需要处理路径

* `mdtest -z 10 -b 2 -I 100 -i 3`:
```
1 tasks, 204700 files/directories

SUMMARY rate: (of 3 iterations)
   Operation                      Max            Min           Mean        Std Dev
   ---------                      ---            ---           ----        -------
   Directory creation        :       6414.762       6255.069       6316.489         70.209
   Directory stat            :       7316.739       7162.594       7238.969         62.937
   Directory removal         :       6747.326       6714.717       6728.476         13.791
   File creation             :       6596.964       6362.179       6488.792         96.733
   File stat                 :       7257.583       7201.616       7230.414         22.877
   File read                 :       7087.792       7035.785       7059.989         21.384
   File removal              :       6954.438       6781.341       6894.574         80.112
   Tree creation             :       7256.664       6523.625       6923.068        302.862
   Tree removal              :       3265.184       3151.862       3214.552         47.043
```
性能太糟糕,原生Ext4的十分之一不到
## Fuse-PassThrough-hp
* `mdtest -z 10 -b 2 -I 100 -i 3`:
```
1 tasks, 204700 files/directories

SUMMARY rate: (of 3 iterations)
   Operation                      Max            Min           Mean        Std Dev
   ---------                      ---            ---           ----        -------
   Directory creation        :      21456.363      20042.273      20599.502        614.951
   Directory stat            :     337163.335     315096.844     329073.336       9923.730
   Directory removal         :      40226.685      34848.305      36840.184       2407.000
   File creation             :      19042.220      18807.180      18948.851        101.852
   File stat                 :      82500.914      81854.990      82168.907        264.007
   File read                 :      44184.419      41551.809      43282.453       1224.116
   File removal              :      28119.107      27203.438      27769.329        403.849
   Tree creation             :      23585.304      15220.313      20176.195       3585.866
   Tree removal              :       8656.656       8459.589       8581.374         86.913
```

* `mpirun -np 4 mdtest -z 10 -b 2 -I 100 -i 3` 启用四进程:
```
4 tasks, 818800 files/directories

SUMMARY rate: (of 3 iterations)
   Operation                      Max            Min           Mean        Std Dev
   ---------                      ---            ---           ----        -------
   Directory creation        :      44451.072      34918.421      40907.812       4258.752
   Directory stat            :    1293883.068    1282751.302    1289148.019       4690.877
   Directory removal         :      48062.707      41867.525      44500.265       2613.211
   File creation             :      47483.731      31759.316      39981.938       6439.664
   File stat                 :     243345.912     234786.578     239238.169       3502.755
   File read                 :     107779.248     102722.766     105224.974       2064.610
   File removal              :      51130.016      40363.833      44418.288       4780.059
   Tree creation             :      15772.672      12624.584      14323.823       1297.340
   Tree removal              :       2126.950       1956.225       2028.148         72.243
```

## NanoFS-KVPassThrough

mdtest '-n' '1' '-d' '/home/zmy/fuse-test/mp'
SUMMARY rate: (of 1 iterations)
     Operation                      Max            Min           Mean        Std Dev
   ---------                      ---            ---           ----        -------
   Directory creation        :       7760.240       7760.240       7760.240          0.000
   Directory stat            :      37627.935      37627.935      37627.935          0.000
   Directory removal         :      22867.074      22867.074      22867.074          0.000
   File creation             :        114.042        114.042        114.042          0.000
   File stat                 :      12455.937      12455.937      12455.937          0.000
   File read                 :       3439.759       3439.759       3439.759          0.000
   File removal              :       3618.128       3618.128       3618.128          0.000
   Tree creation             :       7362.740       7362.740       7362.740          0.000
   Tree removal              :      19659.884      19659.884      19659.884          0.000
-- finished at 09/23/2025 18:41:41 --

## juicefs badger
    慢到发瘟
mdtest -z 10 -b 2 -I 100 -i 3                                                                                                                        ─╯
-- started at 11/05/2025 20:36:26 --

mdtest-3.3.1+dev was launched with 1 total task(s) on 1 node(s)
Command line used: mdtest '-z' '10' '-b' '2' '-I' '100' '-i' '3'
Path: /home/zmy/juice/jfs
FS: 1024.0 TiB   Used FS: 0.0%   Inodes: 10.0 Mi   Used Inodes: 0.0%

Nodemap: 1
1 tasks, 204700 files/directories

SUMMARY rate: (of 3 iterations)
   Operation                      Max            Min           Mean        Std Dev
   ---------                      ---            ---           ----        -------
   Directory creation        :       3058.701       2915.677       2965.310         66.081
   Directory stat            :       7959.216       7137.406       7542.787        335.593
   Directory removal         :       2574.667       2443.097       2492.317         58.600
   File creation             :       2474.023       2447.940       2459.360         10.893
   File stat                 :       8795.493       7661.626       8312.813        477.989
   File read                 :       4369.929       4092.433       4272.386        127.396
   File removal              :       2545.354       2244.927       2404.874        123.419
   Tree creation             :       2761.550       2311.635       2565.339        188.123
   Tree removal              :       1047.046        664.889        804.084        172.407
-- finished at 11/05/2025 20:57:36 --