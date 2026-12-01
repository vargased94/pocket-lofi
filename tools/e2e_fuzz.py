import random, sys
seed, count = int(sys.argv[1]), int(sys.argv[2])
r = random.Random(seed)
keys = ['Left','Right','Up','Down','J','I','K','L','1','2','3','4','Tab','F1','F2','F3','Return','Backspace','Space']
for _ in range(count):
    k = r.choice(keys)
    shift = ' shift' if r.random() < 0.2 else ''
    x = r.random()
    if k == 'Space' and x < 0.1:
        print(f'hold Space 600')          # panic
    elif x < 0.03:
        print(f'wait {r.randint(200, 1500)}')
    else:
        print(f'tap {k}{shift}')
