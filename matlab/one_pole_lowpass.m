p = 0.99;
b = 1-p;
a = [1, -p];
x = ones(1,100);
y = filter(b, a, x);
y(1:3)
plot(y)
r = roots(a)
figure
t = linspace(0, 2*pi, 200);
plot(cos(t), sin(t), '--')
hold on
plot(real(r), imag(r), 'x', 'MarkerSize', 12, 'LineWidth', 2)
axis equal
grid on