# 1-pole lowpass y[n] = a·y[n-1] + (1-a)·x[n], step response, DC gain = 1

a_list = [0.5, 0.9, 0.99]
x = [1]*100

for j in a_list:
    print(f"a = {j}")
    y_prev = 0
    for i in range(len(x)):
        y = j*y_prev + (1-j)*x[i]
        y_prev = y
        print(y)